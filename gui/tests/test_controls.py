import os, shutil, sys
from pathlib import Path
os.environ["QT_QPA_PLATFORM"] = "offscreen"
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import pytest
from PySide6.QtCore import Qt
from PySide6.QtGui import QKeyEvent
from PySide6.QtWidgets import QApplication
from cocvr_config import controls as C
from cocvr_config.app import Window
from cocvr_config.inifile import IniFile
from cocvr_config.widgets import KeyCapture

SRC = Path(__file__).resolve().parents[2] / "src" / "cocvr" / "cocvr.ini"


@pytest.fixture(scope="module")
def app():
    return QApplication.instance() or QApplication([])


def press(w, key, vk=0, sc=0):
    w.keyPressEvent(QKeyEvent(QKeyEvent.KeyPress, key, Qt.NoModifier, sc, vk, 0))


@pytest.mark.parametrize("t", ["", "b0", "b4", "b32", "b99", "k1E", "k39", "kD3", "m0", "m1"])
def test_bind_ida_e_volta(t):
    assert C.format_bind(C.parse_bind(t)) == t


def test_bind_desconhecido_preservado():
    assert C.format_bind(C.parse_bind("xyz")) == "xyz"
    assert C.parse_bind("k1e").n == 0x1E and C.parse_bind(" b4 ").n == 4


def test_capturar_f9_grava_120(app):
    b = KeyCapture("vk")
    b.start()
    press(b, Qt.Key_F9)
    assert b.value() == 120 and b.text() == "F9"
    b.setValue(120)
    assert b.text() == "F9"


def test_capturar_usa_vk_nativo(app):
    b = KeyCapture("vk")
    b.start()
    press(b, Qt.Key_unknown, vk=123)
    assert b.value() == 123


def test_esc_cancela(app):
    b = KeyCapture("vk")
    b.setValue(5)
    b.start()
    press(b, Qt.Key_Escape)
    assert b.value() == 5


def test_todas_as_teclas_vk(app, tmp_path):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    w = Window(p)
    vks = [f for f in w.fields.values() if f.kind == "vk"]
    assert len(vks) >= 9
    for f in vks:
        f.w.start()
        press(f.w, Qt.Key_F9)
        assert f.value() == 120
        f.w.setValue(0)
        f.w.start()
        press(f.w, Qt.Key_F9)
    assert all(f.value_text() == "120" for f in vks)
    for f in vks:
        f.set_text("0")
        assert f.value() == 0 and f.w.text() == "Nenhuma"


def test_editor_de_destino(app, tmp_path):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    w = Window(p)
    f = w.fields["Controls.A"]
    assert f.value() == "b4" and f.w.combo.currentText() == "Ação (usar)"
    for t in ["", "b99", "k1E", "m1", "b12"]:
        f.set_text(t)
        assert f.value() == t
    f.set_text("b99")
    assert f.w.combo.currentText() == "Ação 99 (não confirmada)"
    assert f.w.combo.findText("Ação 5 (não confirmada)") >= 0
    # escolher "Tecla…" e capturar
    f.w.combo.setCurrentIndex(f.w.combo.findData("k"))
    f.w._picked(f.w.combo.currentIndex())
    press(f.w.key, Qt.Key_W, sc=0x11)
    assert f.value() == "k11"


def test_grava_destino_alterado(app, tmp_path, monkeypatch):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    monkeypatch.setattr("cocvr_config.app.game_running", lambda: False)
    w = Window(p)
    w.fields["Controls.B"].w.combo.setCurrentIndex(w.fields["Controls.B"].w.combo.findData("m1"))
    w.fields["Controls.B"].w._picked(w.fields["Controls.B"].w.combo.currentIndex())
    w.fields["VR.ShotKey"].w.start()
    press(w.fields["VR.ShotKey"].w, Qt.Key_F8)
    w.apply()
    ini = IniFile.load(p)
    assert ini.get("Controls", "B") == "m1" and ini.get("VR", "ShotKey") == "119"
