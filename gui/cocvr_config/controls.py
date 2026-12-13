"""Conversoes de teclas e destinos de botao (sem Qt, exceto o mapeamento de eventos em widgets.py)."""
from __future__ import annotations

import re
from dataclasses import dataclass

# -- destinos de botao: bN / kXX / mN / vazio ---------------------------------
BUTTON_KEYS = ["A", "B", "X", "Y", "LTrig", "RTrig", "LGrip", "RGrip", "RStickUp", "RStickDown", "LStick", "RStick"]

# Nomes das acoes da tabela de teclas do jogo, conforme a tela "Key bindings" do jogo (ver comentario do cocvr.ini). Slots 25-32 = teclas 1-8 (a ligacao com cada arma nao foi confirmada).
ACTIONS: dict[int, str] = {
    0: "Frente", 1: "Trás", 2: "Lateral esquerda", 3: "Lateral direita", 4: "Ação (usar)", 7: "Esconder/mostrar arma",
    9: "Agachar", 10: "Pular", 12: "Mirar", 14: "Atirar", 16: "Recarregar", 17: "Inventário", 18: "Cura rápida",
    19: "Pular cena", 20: "Furtivo (Shift)", 21: "Inclinar à esquerda", 22: "Inclinar à direita", 23: "Olhar lateral",
    24: "Furtivo (segurando)",
    **{25 + i: f"Slot de arma {i + 1}" for i in range(8)},
}
MAX_ACTION = 32

_BIND = re.compile(r"^([bkm])([0-9a-fA-F]+)$", re.I)


@dataclass(frozen=True)
class Bind:
    kind: str  # "none" | "b" | "k" | "m" | "raw"
    n: int = 0
    raw: str = ""


def parse_bind(text: str) -> Bind:
    t = (text or "").strip()
    if not t:
        return Bind("none")
    m = _BIND.match(t)
    if m:
        c = m.group(1).lower()
        try:
            return Bind(c, int(m.group(2), 16 if c == "k" else 10))
        except ValueError:
            pass
    return Bind("raw", raw=t)  # valor desconhecido: preservado como esta


def format_bind(b: Bind) -> str:
    if b.kind == "none":
        return ""
    if b.kind == "b":
        return f"b{b.n}"
    if b.kind == "k":
        return f"k{b.n:02X}"
    if b.kind == "m":
        return f"m{b.n}"
    return b.raw


def action_name(n: int) -> str:
    return ACTIONS.get(n) or f"Ação {n} (não confirmada)"


def describe_bind(b: Bind) -> str:
    if b.kind == "none":
        return "Nada"
    if b.kind == "b":
        return action_name(b.n)
    if b.kind == "k":
        return f"Tecla {dik_name(b.n)}"
    if b.kind == "m":
        return {0: "Mouse esq.", 1: "Mouse dir."}.get(b.n, f"Mouse {b.n}")
    return b.raw


# -- codigos VK (Windows) -------------------------------------------------------
VK_NAMES: dict[int, str] = {
    8: "Backspace", 9: "Tab", 13: "Enter", 19: "Pause", 20: "Caps Lock", 27: "Esc", 32: "Espaço",
    33: "PgUp", 34: "PgDn", 35: "End", 36: "Home", 37: "←", 38: "↑", 39: "→", 40: "↓",
    44: "PrtSc", 45: "Insert", 46: "Delete", 144: "Num Lock", 145: "Scroll Lock",
    **{48 + i: str(i) for i in range(10)},
    **{65 + i: chr(65 + i) for i in range(26)},
    **{96 + i: f"Num {i}" for i in range(10)},
    **{111 + i: f"F{i}" for i in range(1, 25)},
}


def vk_name(vk: int) -> str:
    if vk == 0:
        return "Nenhuma"
    return VK_NAMES.get(vk, f"VK {vk}")


def qt_key_to_vk(key: int) -> int:
    """Qt.Key -> codigo VK (0 = desconhecida). Usado quando o evento nao traz nativeVirtualKey."""
    if 0x41 <= key <= 0x5A or 0x30 <= key <= 0x39:  # A-Z, 0-9 coincidem
        return key
    if 0x01000030 <= key <= 0x01000047:  # F1-F24
        return 111 + (key - 0x01000030) + 1
    return _QT_SPECIAL_VK.get(key, 0)


_QT_SPECIAL_VK = {
    0x01000000: 27, 0x01000001: 9, 0x01000003: 8, 0x01000004: 13, 0x01000005: 13, 0x01000006: 45, 0x01000007: 46,
    0x01000008: 19, 0x01000009: 44, 0x01000010: 36, 0x01000011: 35, 0x01000012: 37, 0x01000013: 38,
    0x01000014: 39, 0x01000015: 40, 0x01000016: 33, 0x01000017: 34, 0x01000024: 20, 0x01000025: 144,
    0x01000026: 145, 0x20: 32,
}

# -- scancodes DirectInput (DIK_*) ---------------------------------------------
_DIK_ROWS = {
    "1234567890": 0x02, "QWERTYUIOP": 0x10, "ASDFGHJKL": 0x1E, "ZXCVBNM": 0x2C,
}
DIK_NAMES: dict[int, str] = {}
for _row, _base in _DIK_ROWS.items():
    for _i, _c in enumerate(_row):
        DIK_NAMES[_base + _i] = _c
DIK_NAMES.update({
    0x01: "Esc", 0x0C: "-", 0x0D: "=", 0x0E: "Backspace", 0x0F: "Tab", 0x1A: "[", 0x1B: "]", 0x1C: "Enter",
    0x1D: "Ctrl esq.", 0x27: ";", 0x28: "'", 0x29: "`", 0x2A: "Shift esq.", 0x2B: "\\", 0x33: ",", 0x34: ".",
    0x35: "/", 0x36: "Shift dir.", 0x37: "Num *", 0x38: "Alt esq.", 0x39: "Espaço", 0x3A: "Caps Lock",
    0x45: "Num Lock", 0x46: "Scroll Lock", 0x57: "F11", 0x58: "F12",
    **{0x3B + i: f"F{i + 1}" for i in range(10)},
    **{0x47 + i: n for i, n in enumerate(["Num 7", "Num 8", "Num 9", "Num -", "Num 4", "Num 5", "Num 6", "Num +",
                                          "Num 1", "Num 2", "Num 3", "Num 0", "Num ."])},
    0x9D: "Ctrl dir.", 0xB8: "Alt dir.", 0xC7: "Home", 0xC8: "↑", 0xC9: "PgUp", 0xCB: "←", 0xCD: "→",
    0xCF: "End", 0xD0: "↓", 0xD1: "PgDn", 0xD2: "Insert", 0xD3: "Delete",
})
_VK_TO_DIK = {
    **{ord(n): c for c, n in DIK_NAMES.items() if len(n) == 1 and n.isalnum()},
    **{111 + int(n[1:]): c for c, n in DIK_NAMES.items() if n.startswith("F") and n[1:].isdigit()},
    8: 0x0E, 9: 0x0F, 13: 0x1C, 27: 0x01, 32: 0x39, 20: 0x3A, 16: 0x2A, 17: 0x1D, 18: 0x38,
    33: 0xC9, 34: 0xD1, 35: 0xCF, 36: 0xC7, 37: 0xCB, 38: 0xC8, 39: 0xCD, 40: 0xD0, 45: 0xD2, 46: 0xD3,
}


def dik_name(code: int) -> str:
    return DIK_NAMES.get(code, f"0x{code:02X}")


def vk_to_dik(vk: int) -> int:
    return _VK_TO_DIK.get(vk, 0)


def scancode_to_dik(sc: int) -> int:
    """Scancode nativo do Qt/Windows (0x100 = estendida) -> DIK."""
    return (sc & 0x7F) | 0x80 if sc & 0x100 else sc & 0xFF
