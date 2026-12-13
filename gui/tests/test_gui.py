import os, shutil, sys
from pathlib import Path
os.environ["QT_QPA_PLATFORM"] = "offscreen"
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import pytest
from PySide6.QtWidgets import QApplication
from cocvr_config.app import Window
from cocvr_config.inifile import IniFile

SRC = Path(__file__).resolve().parents[2] / "src" / "cocvr" / "cocvr.ini"


@pytest.fixture(scope="module")
def app():
    return QApplication.instance() or QApplication([])


def test_janela_edita_e_grava(app, tmp_path, monkeypatch):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    monkeypatch.setattr("cocvr_config.app.game_running", lambda: False)
    w = Window(p)
    assert w.tabs.count() == 9
    f = w.fields["Controls.Deadzone"]
    assert f.e.is_default(f.value())
    f.w.setValue(50)
    assert "●" in f.label.text() and len(w.dirty()) == 1
    w.fields["VR.Enable"].w.setChecked(False)
    assert not w.fields["VR.Stereo"].row.isEnabled()
    w.fields["VR.Enable"].w.setChecked(True)
    w.apply()
    ini = IniFile.load(p)
    assert ini.get("Controls", "Deadzone") == "50"
    a, b = SRC.read_text().splitlines(), p.read_text().splitlines()
    assert [i for i, (x, y) in enumerate(zip(a, b)) if x != y] == [a.index("Deadzone=30")]


def test_todos_com_tooltip(app, tmp_path):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    w = Window(p)
    assert all(f.label.toolTip() and f.w.toolTip() for f in w.fields.values())


def test_lanterna_e_mao_visuais(app, tmp_path, monkeypatch):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    monkeypatch.setattr("cocvr_config.app.game_running", lambda: False)
    w = Window(p)
    w.fields["Light.ConeOutDeg"].w.setValue(40)
    w.fields["Light.RangeM"].w.setValue(30)
    assert (w.cone.out_deg, w.cone.range_m) == (40, 30)
    w.fields["Light.ConeInDeg"].slider.setValue(20)
    assert w.cone.in_deg == 20
    w.fields["Light.BeamR"].w.setValue(50)
    w.fields["Light.BeamG"].w.setValue(0)
    w.fields["Light.BeamB"].w.setValue(200)
    assert w.swatch.color == (128, 0, 255)
    w.cone.grab()  # desenha sem erro
    h = w.fields["Arms.Hand"]
    h.w.btns["L"].click()
    w.apply()
    assert IniFile.load(p).get("Arms", "Hand") == "L"
    h.w.btns["R"].click()
    w.apply()
    assert IniFile.load(p).get("Arms", "Hand") == "R"
