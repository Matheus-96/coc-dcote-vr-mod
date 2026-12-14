"""Fase 9b: painel de controles por acao e captura do botao no proprio controle."""
from __future__ import annotations

import sys
from pathlib import Path

from PySide6.QtCore import QProcess, QTimer, Signal
from PySide6.QtWidgets import (QComboBox, QDialog, QDialogButtonBox, QGridLayout, QGroupBox, QHBoxLayout, QLabel,
                               QPushButton, QToolButton, QVBoxLayout, QWidget)

from . import actions as A
from . import controls as C
from .model import game_running
from .widgets import KeyCapture

HELPER = "cocvr-capture.exe"
FIXED = [("Menu", "toque = Esc; segurar = recentrar"), ("Analógico esquerdo", "andar"),
         ("Analógico direito", "girar (nos menus, cursor)"), ("A / B nos menus", "Enter / Esc"),
         ("Gatilho da mão da arma nos menus", "clique")]


def helper_path() -> Path | None:
    if getattr(sys, "frozen", False):
        dirs = [Path(sys.executable).parent]
    else:
        dirs = [Path(__file__).resolve().parents[2] / "build" / "src" / "capture"]
    return next((d / HELPER for d in dirs if (d / HELPER).is_file()), None)


class CaptureDialog(QDialog):
    """Roda o cocvr-capture e devolve (botao fisico, segurar) em self.result_slot."""

    def __init__(self, parent, exe: Path, hold_ms: int, hold_buttons: list[str]):
        super().__init__(parent)
        self.setWindowTitle("Capturar botão")
        self.exe, self.hold_ms, self.hold_buttons = exe, hold_ms, hold_buttons
        self.result_slot: tuple[str, bool] | None = None
        self.button: str | None = None
        self.buf = ""
        v = QVBoxLayout(self)
        self.msg = QLabel("Abrindo o OpenXR… (headset conectado, jogo fechado)")
        self.msg.setWordWrap(True)
        self.msg.setMinimumWidth(360)
        v.addWidget(self.msg)
        bb = QDialogButtonBox(QDialogButtonBox.Cancel)
        bb.rejected.connect(self.reject)
        v.addWidget(bb)
        self.timer = QTimer(self)
        self.timer.setSingleShot(True)
        self.timer.timeout.connect(self._held)
        self.proc = QProcess(self)
        self.proc.readyReadStandardOutput.connect(self._read)
        self.proc.finished.connect(self._finished)
        self.proc.errorOccurred.connect(lambda _e: self.msg.setText(f"Não foi possível abrir {exe.name}."))
        self.finished.connect(self._stop)

    def start(self):
        self.proc.start(str(self.exe), ["30"])

    def _read(self):
        self.buf += bytes(self.proc.readAllStandardOutput()).decode("utf-8", "replace")
        *lines, self.buf = self.buf.split("\n")
        for line in lines:
            self.feed(line.strip())

    def feed(self, line: str):
        """Uma linha do auxiliar."""
        if self.result_slot:
            return
        if line.startswith("STATE ") and self.button is None:
            state = {"1": "ociosa", "2": "pronta", "3": "sincronizada", "4": "visível, sem foco: coloque o headset",
                     "5": "com foco, sem entrada dos controles: pegue um controle"}.get(line[6:], line[6:])
            self.msg.setText(f"Sessão OpenXR {state}.")
        elif line == "READY":
            self.msg.setText("Aperte o botão no controle. Para “segurar”, mantenha apertado até a janela fechar.")
        elif line.startswith("ERR"):
            self.msg.setText(f"Falha no OpenXR ({line[4:]}). O headset está conectado pelo Virtual Desktop?")
        elif line.endswith(" down") and self.button is None:
            name = line.split()[0]
            if name in A.NAMES:
                self.button = name
                if name in self.hold_buttons:
                    self.timer.start(self.hold_ms)
                self.msg.setText(f"{A.NAMES[name]}…")
        elif self.button and line == f"{self.button} up":
            self._done(False)

    def _held(self):
        self._done(True)

    def _done(self, hold: bool):
        self.timer.stop()
        self.result_slot = (self.button, hold)
        self.accept()

    def _finished(self, *_):
        if not self.result_slot and not self.msg.text().startswith("Falha"):
            self.msg.setText("A captura terminou sem botão. Feche e tente de novo com o headset na cabeça.")

    def _stop(self, *_):
        self.timer.stop()
        if self.proc.state() == QProcess.NotRunning:
            return
        self.proc.finished.disconnect(self._finished)
        self.proc.write(b"q\n")
        if not self.proc.waitForFinished(1500):
            self.proc.kill()
            self.proc.waitForFinished(1000)


class ActionPanel(QWidget):
    """Uma linha por acao. Le os valores por `get()` e pede mudancas por `changed(dict, avisos)`."""

    changed = Signal(dict, list)

    def __init__(self, get, hold_ms):
        super().__init__()
        self.get, self.hold_ms = get, hold_ms  # get() -> (vals, hand)
        self.extra: list[str] = []  # teclas acrescentadas e ainda sem botao
        self.show_slots = False
        self._sig = None
        self.rows: dict[str, tuple[list[QToolButton], QComboBox]] = {}
        self.outer = QVBoxLayout(self)
        self.outer.setContentsMargins(0, 0, 0, 0)
        self.body: QWidget | None = None

    def render(self):
        vals, hand = self.get()
        sig = (tuple(vals.get(k, "") for k in A.KEYS), hand, tuple(self.extra), self.show_slots)
        if sig == self._sig:
            return
        self._sig = sig
        if self.body:
            self.outer.removeWidget(self.body)
            self.body.hide()
            self.body.deleteLater()
        self.rows = {}
        self.body = QWidget()
        v = QVBoxLayout(self.body)
        v.setContentsMargins(0, 0, 0, 0)
        used = A.assigned(vals, hand)
        main = [f"b{n}" for n in A.MAIN_ACTIONS]
        slots = [f"b{n}" for n in A.SLOT_ACTIONS]
        v.addWidget(self._group("Ações", main, used, vals))
        v.addWidget(self._group("Mod", [A.WHEEL, A.SHOT, A.LAMP], used, vals))

        toggle = QPushButton(("▾" if self.show_slots else "▸") + " Teclas de arma 1–8")
        toggle.setFlat(True)
        toggle.clicked.connect(self._toggle_slots)
        v.addWidget(toggle)
        if self.show_slots:
            v.addWidget(self._group("", slots, used, vals))

        known = set(main + slots + list(A.SPECIAL_KEY))
        others = list(dict.fromkeys(["m0", "m1"] + [t for t in used if t not in known] + self.extra))
        box = self._group("Outros", others, used, vals)
        add = KeyCapture("dik")
        add.setText("Adicionar tecla…")
        add.valueChanged.connect(lambda: self._add_key(add.value()))
        add.cancelled.connect(lambda: add.setText("Adicionar tecla…"))
        box.layout().addWidget(add, box.layout().rowCount(), 0)
        v.addWidget(box)

        fixed = QGroupBox("Fixos (não mudam)")
        g = QGridLayout(fixed)
        for i, (what, does) in enumerate(FIXED):
            g.addWidget(QLabel(what), i, 0)
            g.addWidget(QLabel(does), i, 1)
        g.setColumnStretch(1, 1)
        v.addWidget(fixed)
        self.outer.addWidget(self.body)

    def _group(self, title, targets, used, vals) -> QGroupBox:
        box = QGroupBox(title)
        g = QGridLayout(box)
        g.setColumnStretch(1, 1)
        exe = helper_path()
        for i, t in enumerate(targets):
            g.addWidget(QLabel(A.label(t)), i, 0)
            chips = QWidget()
            h = QHBoxLayout(chips)
            h.setContentsMargins(0, 0, 0, 0)
            buttons = []
            for phys, hold in used.get(t, []):
                b = QToolButton()
                pulse = t not in A.SPECIAL_KEY and A.pulse_tap(vals, self.get()[1], phys, hold)
                text = A.slot_label(phys, hold, None if t in A.SPECIAL_KEY or t == A.SKIP else vals)
                b.setText(f"{text}{' (toque, pulso)' if pulse else ''}  ✕")
                b.setToolTip("Tirar este botão" + (". O toque dispara ao soltar, como pulso curto: ação que precisa ficar apertada não funciona." if pulse else ""))
                b.clicked.connect(lambda _=False, t=t, p=phys, hd=hold: self.remove(t, p, hd))
                h.addWidget(b)
                buttons.append(b)
            h.addStretch(1)
            g.addWidget(chips, i, 1)
            combo = QComboBox()
            combo.addItem("Adicionar botão…", None)
            for phys, hold in A.slots_for(t):
                combo.addItem(A.slot_label(phys, hold), (phys, hold))
            combo.activated.connect(lambda ix, c=combo, t=t: self._picked(t, c.itemData(ix)))
            g.addWidget(combo, i, 2)
            cap = QToolButton()
            cap.setText("Capturar")
            cap.setEnabled(exe is not None)
            cap.setToolTip("Apertar o botão no controle (headset conectado, jogo fechado)" if exe else f"{HELPER} não encontrado")
            cap.clicked.connect(lambda _=False, t=t: self.capture(t))
            g.addWidget(cap, i, 3)
            self.rows[t] = (buttons, combo)
        return box

    def _toggle_slots(self):
        self.show_slots = not self.show_slots
        self.render()

    def _add_key(self, code: int):
        t = C.format_bind(C.Bind("k", code))
        if t not in self.extra:
            self.extra.append(t)
        self.render()

    def _picked(self, target, slot):
        if slot:
            self.add(target, slot[0], slot[1])

    def add(self, target: str, phys: str, hold: bool = False):
        vals, hand = self.get()
        ch, warn = A.assign(vals, hand, target, phys, hold)
        self._sig = None  # o combo volta a "Adicionar" mesmo sem mudanca
        self.changed.emit(ch, warn)

    def remove(self, target: str, phys: str, hold: bool):
        _, hand = self.get()
        self.changed.emit(A.unassign(hand, target, phys, hold), [])

    def capture(self, target: str):
        if game_running():
            self.changed.emit({}, ["Feche o jogo antes de capturar."])
            return
        exe = helper_path()
        if not exe:
            return
        slots = A.slots_for(target)
        dlg = CaptureDialog(self, exe, self.hold_ms(), [p for p, hd in slots if hd])
        dlg.start()
        if dlg.exec() != QDialog.Accepted or not dlg.result_slot:
            return
        phys, hold = dlg.result_slot
        if (phys, hold) not in slots:
            self.changed.emit({}, [f"{A.label(target)} não pode ficar em {A.slot_label(phys, hold)}."])
            return
        self.add(target, phys, hold)
