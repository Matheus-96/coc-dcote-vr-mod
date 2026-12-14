import os, shutil, sys
from pathlib import Path
os.environ["QT_QPA_PLATFORM"] = "offscreen"
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import pytest
from PySide6.QtWidgets import QApplication
from cocvr_config import actions as A
from cocvr_config.actionpanel import CaptureDialog
from cocvr_config.app import Window
from cocvr_config.inifile import IniFile

SRC = Path(__file__).resolve().parents[2] / "src" / "cocvr" / "cocvr.ini"
BASE = {"A": "b4", "B": "b17", "X": "b16", "Y": "b19", "LTrig": "b18", "RTrig": "b14", "RGrip": "b12",
        "LStick": "b24", "WeaponWheel": "Y", "ShotButton": "RStick"}


@pytest.fixture(scope="module")
def app():
    return QApplication.instance() or QApplication([])


@pytest.mark.parametrize("hand,key", [("R", "RTrig"), ("L", "LTrig")])
def test_gatilho_fisico(hand, key):
    # "atirar" (b14) esta em RTrig no ini: o fisico e o direito com R e o esquerdo com L
    phys = "RTrig" if hand == "R" else "LTrig"
    assert A.assigned(BASE, hand)["b14"] == [(phys, False)]
    ch, _ = A.assign(BASE, hand, "b10", "LTrig" if hand == "L" else "RTrig")
    assert ch == {"RTrig": "b10"}
    ch, _ = A.assign(BASE, hand, "b10", "RTrig")
    assert ch == {A.ini_key("RTrig", hand): "b10"}
    assert A.unassign(hand, "b14", phys) == {"RTrig": ""}


def test_botao_em_uso_sai_da_acao_antiga():
    ch, warn = A.assign(BASE, "R", "b10", "X")
    assert ch == {"X": "b10"} and len(warn) == 1 and "Recarregar" in warn[0]
    ch, warn = A.assign(BASE, "R", "b10", "X", True)
    assert ch == {"X_Hold": "b10"} and len(warn) == 1 and "pulso" in warn[0]


def test_aviso_toque_vira_pulso():
    ch, warn = A.assign(BASE, "R", "b10", "LStick", True)
    assert ch == {"LStick_Hold": "b10"} and len(warn) == 1 and "Furtivo (segurando)" in warn[0]
    v = dict(BASE, **ch)
    assert A.pulse_tap(v, "R", "LStick", False) and not A.pulse_tap(BASE, "R", "LStick", False)
    assert "pulso" in A.assign(v, "R", "b20", "LStick")[1][-1]  # trocar o toque depois tambem avisa


def test_print_ocupa_o_botao_inteiro():
    v = dict(BASE, X_Hold="b17")
    ch, warn = A.assign(v, "R", A.SHOT, "X")
    assert ch == {"X": "", "X_Hold": "", "ShotButton": "X"} and len(warn) == 2
    ch, _ = A.assign(BASE, "R", "b10", "RStick", True)
    assert ch == {"RStick_Hold": "b10", "ShotButton": ""}


def test_roda():
    ch, warn = A.assign(dict(BASE, X_Hold="b17"), "R", A.WHEEL, "X")
    assert ch == {"X": "b19", "X_Hold": "", "WeaponWheel": "X"} and len(warn) == 2
    assert A.assign(BASE, "R", "b19", "Y")[0] == {"Y": "b19"}  # pular cena convive com a roda
    assert A.assign(BASE, "R", "b10", "Y")[0]["WeaponWheel"] == ""
    assert A.assigned(dict(BASE, Y_Hold="b4"), "R")["b4"] == [("A", False)]
    with pytest.raises(ValueError):
        A.assign(BASE, "R", "b4", "LTrig", True)


def test_painel_grava(app, tmp_path, monkeypatch):
    p = tmp_path / "cocvr.ini"
    shutil.copy(SRC, p)
    monkeypatch.setattr("cocvr_config.app.game_running", lambda: False)
    w = Window(p)
    buttons, combo = w.panel.rows["b10"]
    assert [b.text() for b in buttons] == ["Analógico dir. ↑  ✕"]
    combo.activated.emit(combo.findText("B (segurar)"))
    assert w.fields["Controls.B_Hold"].value() == "b10"
    w.panel.rows["b14"][0][0].click()  # tira "atirar" do gatilho
    w.fields["Arms.Hand"].w.btns["L"].click()
    assert [b.text() for b in w.panel.rows["b18"][0]] == ["Gatilho direito  ✕"]
    w.panel.add("b14", "LTrig")
    w.apply()
    ini = IniFile.load(p)
    assert ini.get("Controls", "B_Hold") == "b10" and ini.get("Controls", "RTrig") == "b14"


def test_grava_em_ini_sem_as_chaves_novas(app, tmp_path, monkeypatch):
    p = tmp_path / "cocvr.ini"
    p.write_text("[Controls]\nA=b4\n", encoding="utf-8")
    monkeypatch.setattr("cocvr_config.app.game_running", lambda: False)
    w = Window(p)
    w.panel.add("b10", "A", True)
    w.apply()
    assert IniFile.load(p).get("Controls", "A_Hold") == "b10"


@pytest.mark.parametrize("lines,result", [(["READY", "X down", "X up"], ("X", False)),
                                          (["READY", "LTrig down", "X down", "LTrig up"], ("LTrig", False))])
def test_captura_toque(app, lines, result):
    d = CaptureDialog(None, Path("x.exe"), 1500, A.HOLD_BUTTONS)
    for line in lines:
        d.feed(line)
    assert d.result_slot == result


def test_captura_segurar(app):
    d = CaptureDialog(None, Path("x.exe"), 1500, A.HOLD_BUTTONS)
    d.feed("A down")
    assert d.timer.isActive()
    d._held()
    d.feed("A up")
    assert d.result_slot == ("A", True)
