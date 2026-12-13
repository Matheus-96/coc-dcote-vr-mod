"""Widgets de controles: captura de tecla e destino de botao."""
from __future__ import annotations

from PySide6.QtCore import QPointF, QRectF, Qt, Signal
from PySide6.QtGui import QColor, QPainter
from PySide6.QtWidgets import QButtonGroup, QComboBox, QFrame, QHBoxLayout, QPushButton, QWidget

from . import controls as C


class KeyCapture(QPushButton):
    """Botao “capturar tecla”: clique e aperte a tecla. mode = "vk" (codigo VK) ou "dik" (DirectInput)."""

    valueChanged = Signal()
    cancelled = Signal()

    def __init__(self, mode: str = "vk"):
        super().__init__()
        self.mode = mode
        self._value = 0
        self._capturing = False
        self.setToolTip("Clique e aperte a tecla desejada (Esc cancela).")
        self.setMinimumWidth(110)
        self.clicked.connect(self.start)
        self._show()

    def value(self) -> int:
        return self._value

    def setValue(self, v: int):
        self._value = int(v)
        self._capturing = False
        self._show()

    def _show(self):
        if self._capturing:
            self.setText("Aperte uma tecla…")
        elif self.mode == "vk":
            self.setText(C.vk_name(self._value))
        else:
            self.setText(C.dik_name(self._value) if self._value else "Capturar…")

    def start(self):
        self._capturing = True
        self._show()
        self.setFocus()
        self.grabKeyboard()

    def _finish(self):
        self._capturing = False
        self.releaseKeyboard()
        self._show()

    def _code(self, ev) -> int:
        vk = ev.nativeVirtualKey() or C.qt_key_to_vk(ev.key())
        if self.mode == "vk":
            return vk
        sc = ev.nativeScanCode()
        return C.scancode_to_dik(sc) if sc else C.vk_to_dik(vk)

    def keyPressEvent(self, ev):
        if not self._capturing:
            return super().keyPressEvent(ev)
        if ev.key() == Qt.Key_Escape:
            self._finish()
            self.cancelled.emit()
            return
        if ev.isAutoRepeat():
            return
        code = self._code(ev)
        if code <= 0:
            return  # tecla nao mapeada: continua esperando
        self._value = code
        self._finish()
        self.valueChanged.emit()

    def focusOutEvent(self, ev):
        if self._capturing:
            self._finish()
            self.cancelled.emit()
        super().focusOutEvent(ev)


class BindEditor(QWidget):
    """Destino de um botao do controle: acao do jogo por nome, tecla, mouse ou nada (bN / kXX / mN / vazio)."""

    valueChanged = Signal()

    def __init__(self):
        super().__init__()
        self._text = ""
        h = QHBoxLayout(self)
        h.setContentsMargins(0, 0, 0, 0)
        self.combo = QComboBox()
        self.combo.setMinimumWidth(150)
        self._fill()
        self.combo.activated.connect(self._picked)
        self.key = KeyCapture("dik")
        self.key.valueChanged.connect(self._key_captured)
        self.key.cancelled.connect(lambda: self._sync())
        h.addWidget(self.combo, 1)
        h.addWidget(self.key)

    def _fill(self):
        c = self.combo
        c.addItem("Nada", "")
        for n in sorted(C.ACTIONS):
            c.addItem(C.ACTIONS[n], f"b{n}")
        c.insertSeparator(c.count())
        c.addItem("Tecla…", "k")
        c.addItem("Mouse esq.", "m0")
        c.addItem("Mouse dir.", "m1")
        c.insertSeparator(c.count())
        for n in range(C.MAX_ACTION + 1):
            if n not in C.ACTIONS:
                c.addItem(C.action_name(n), f"b{n}")

    def value(self) -> str:
        return self._text

    def setValue(self, text: str):
        self._text = (text or "").strip()
        self._sync()

    def _sync(self):
        b = C.parse_bind(self._text)
        c = self.combo
        key = "k" if b.kind == "k" else C.format_bind(b)
        i = c.findData(key)
        if i < 0:
            c.addItem(C.describe_bind(b), key)
            i = c.count() - 1
        c.blockSignals(True)
        c.setCurrentIndex(i)
        c.blockSignals(False)
        self.key.setVisible(b.kind == "k")
        if b.kind == "k":
            self.key.setValue(b.n)

    def _picked(self, i: int):
        data = self.combo.itemData(i)
        if data == "k":
            if C.parse_bind(self._text).kind != "k":
                self._text = ""
            self.key.setVisible(True)
            self.key.start()
            return
        self._text = data
        self._sync()
        self.valueChanged.emit()

    def _key_captured(self):
        self._text = C.format_bind(C.Bind("k", self.key.value()))
        self._sync()
        self.valueChanged.emit()


def beam_rgb(r: int, g: int, b: int) -> tuple[int, int, int]:
    """BeamR/G/B (% do canal, 0..200) -> cor 0..255."""
    return tuple(max(0, min(255, round(v * 255 / 100))) for v in (r, g, b))


class ConeView(QWidget):
    """Vista de cima do feixe: miolo pleno (ConeInDeg), borda (ConeOutDeg), alcance (RangeM) e cor (BeamR/G/B)."""

    MAX_RANGE = 60

    def __init__(self):
        super().__init__()
        self.in_deg, self.out_deg, self.range_m = 13, 25, 14
        self.rgb = (100, 93, 52)
        self.setMinimumSize(260, 200)

    def setCone(self, in_deg, out_deg, range_m):
        self.in_deg, self.out_deg, self.range_m = in_deg, out_deg, range_m
        self.update()

    def setBeam(self, r, g, b):
        self.rgb = (r, g, b)
        self.update()

    def paintEvent(self, ev):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        p.fillRect(self.rect(), QColor("#1b1b1f"))
        w, h = self.width(), self.height()
        ox, oy = w / 2, h - 14
        full = oy - 10
        rad = full * (self.range_m / self.MAX_RANGE) ** 0.5  # raiz: alcances curtos continuam visiveis
        c = QColor(*beam_rgb(*self.rgb))
        for deg, alpha in ((self.out_deg, 90), (min(self.in_deg, self.out_deg), 190)):
            col = QColor(c)
            col.setAlpha(alpha)
            p.setPen(Qt.NoPen)
            p.setBrush(col)
            # drawPie: angulos em 1/16 de grau, 0 = leste; o feixe aponta para cima (90 graus)
            p.drawPie(QRectF(ox - rad, oy - rad, 2 * rad, 2 * rad), int((90 - deg) * 16), int(2 * deg * 16))
        p.setBrush(QColor("#ddd"))
        p.drawEllipse(QPointF(ox, oy), 4, 4)
        p.setPen(QColor("#aaa"))
        p.drawText(8, 16, f"{self.range_m} m · miolo ±{self.in_deg}° · borda ±{self.out_deg}°")


class ColorSwatch(QFrame):
    """Amostra da cor do feixe."""

    def __init__(self):
        super().__init__()
        self.setFixedSize(60, 32)
        self.setFrameShape(QFrame.Box)
        self.set_rgb(100, 93, 52)

    def set_rgb(self, r, g, b):
        rr, gg, bb = beam_rgb(r, g, b)
        self.color = (rr, gg, bb)
        self.setStyleSheet(f"background-color: rgb({rr},{gg},{bb});")


class HandSelector(QWidget):
    """Seletor grande Destro/Canhoto ("R"/"L")."""

    valueChanged = Signal()

    def __init__(self):
        super().__init__()
        h = QHBoxLayout(self)
        h.setContentsMargins(0, 0, 0, 0)
        self.group = QButtonGroup(self)
        self.group.setExclusive(True)
        self.btns = {}
        for val, txt in (("R", "Destro"), ("L", "Canhoto")):
            b = QPushButton(txt)
            b.setCheckable(True)
            b.setMinimumHeight(44)
            b.setStyleSheet("font-size:15px; font-weight:bold;")
            self.group.addButton(b)
            self.btns[val] = b
            h.addWidget(b, 1)
        self.btns["R"].setChecked(True)
        self.group.buttonClicked.connect(lambda *_: self.valueChanged.emit())

    def value(self) -> str:
        return "L" if self.btns["L"].isChecked() else "R"

    def setValue(self, v: str):
        self.btns["L" if str(v).strip().upper() == "L" else "R"].setChecked(True)
