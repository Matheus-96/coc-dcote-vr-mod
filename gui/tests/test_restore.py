import os, shutil, sys
from pathlib import Path
os.environ["QT_QPA_PLATFORM"] = "offscreen"
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import pytest
from cocvr_config import restore
from cocvr_config.inifile import IniFile
from cocvr_config.model import Schema

SRC = Path(__file__).resolve().parents[2] / "src" / "cocvr" / "cocvr.ini"


@pytest.fixture
def ini(tmp_path):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    return p


def _edit(p):
    i = IniFile.load(p)
    i.set("VR", "ScreenWidthCm", "999")
    i.set("VR", "EyeOffsetCm", "17")
    sec = [k for s, k, _ in i.items() if s == "ArmsGrip"][0]
    i.set("ArmsGrip", sec, "123")
    i.save(p)
    return sec


def test_default_embutido_cobre_o_esquema():
    s = Schema()
    assert not [(a, b) for a, b, _ in IniFile.load(restore.DEFAULT_INI).items() if s.find(a, b) is None]


def test_reset_global_grava_backup_e_iguala_padrao(ini):
    _edit(ini)
    antes = ini.read_bytes()
    bak = restore.reset_global(ini, keep_user=False)
    assert bak.read_bytes() == antes and bak.name.startswith("cocvr.ini.bak-")
    assert ini.read_bytes() == restore.DEFAULT_INI.read_bytes()


def test_reset_mantem_armsgrip_e_olhos(ini):
    k = _edit(ini)
    restore.reset_global(ini, keep_user=True)
    n = IniFile.load(ini)
    assert n.get("VR", "EyeOffsetCm") == "17" and n.get("ArmsGrip", k) == "123"
    assert n.get("VR", "ScreenWidthCm") != "999"


def test_restaurar_backup_exato(ini):
    _edit(ini)
    salvo = ini.read_bytes()
    restore.reset_global(ini, keep_user=False)
    bak = restore.list_backups(ini)[0]
    restore.restore_backup(ini, bak)
    assert ini.read_bytes() == salvo
    assert len(restore.list_backups(ini)) == 2  # o reset + o atual guardado


def test_perfil_ida_e_volta(tmp_path):
    s = Schema()
    vals = restore.default_profile(s)
    vals["VR.ScreenWidthCm"] = "321"
    restore.save_profile("Conforto máximo", vals, tmp_path)
    assert restore.list_profiles(tmp_path) == ["Conforto máximo"]
    assert restore.load_profile("Conforto máximo", tmp_path) == vals
    restore.delete_profile("Conforto máximo", tmp_path)
    assert restore.list_profiles(tmp_path) == []


def test_gui_perfil_e_reset_de_campo(tmp_path, ini):
    from PySide6.QtWidgets import QApplication
    from cocvr_config.app import Window
    QApplication.instance() or QApplication([])
    w = Window(ini)
    w.profiles_folder = tmp_path
    f = w.fields["Controls.Deadzone"]
    f.w.setValue(f.e.max)
    assert f.reset_btn.isEnabled()
    prof = w.current_profile()
    restore.save_profile("x", prof, tmp_path)
    f.reset_btn.click()
    assert f.e.is_default(f.value())
    w.apply_profile(restore.load_profile("x", tmp_path))
    assert w.current_profile() == prof
