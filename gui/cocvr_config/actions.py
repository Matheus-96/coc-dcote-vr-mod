"""Fase 9b: visao por acao dos botoes (sem Qt).

`vals` = {chave do ini: valor} com os botoes, os <botao>_Hold, WeaponWheel, ShotButton e LanternButton.
Um slot e (botao FISICO, segurar). Com Hand=L o mod troca LTrig/RTrig depois de ler o ini.
Um alvo e um destino bN/kXX/mN ou um especial: WHEEL, SHOT, LAMP.
"""
from __future__ import annotations

from . import controls as C

WHEEL, SHOT, LAMP = "wheel", "shot", "lamp"
SPECIAL_KEY = {WHEEL: "WeaponWheel", SHOT: "ShotButton", LAMP: "LanternButton"}
SKIP = "b19"  # o toque no botao da roda sempre pula a cena

PHYSICAL = ["A", "B", "X", "Y", "LTrig", "RTrig", "LGrip", "RGrip", "LStick", "RStick", "RStickUp", "RStickDown"]
HOLD_BUTTONS = ["A", "B", "X", "Y", "LStick", "RStick"]
SPECIAL_BUTTONS = {
    WHEEL: ["Y", "X", "A", "B", "LStick", "RStick", "LGrip", "RGrip"],
    SHOT: ["RStick", "LStick", "X", "A", "B", "Y", "LGrip", "RGrip"],
    LAMP: ["RStick", "LStick", "A", "B", "X", "Y", "LGrip", "RGrip"],
}
KEYS = PHYSICAL + [b + "_Hold" for b in HOLD_BUTTONS] + list(SPECIAL_KEY.values())

NAMES = {
    "A": "A", "B": "B", "X": "X", "Y": "Y", "LTrig": "Gatilho esquerdo", "RTrig": "Gatilho direito",
    "LGrip": "Grip esquerdo", "RGrip": "Grip direito", "LStick": "Clique do analógico esq.",
    "RStick": "Clique do analógico dir.", "RStickUp": "Analógico dir. ↑", "RStickDown": "Analógico dir. ↓",
}

# linhas sempre visiveis (acoes confirmadas); 0-3 ficam no analogico esquerdo
MAIN_ACTIONS = [4, 14, 16, 12, 10, 9, 17, 18, 19, 20, 24, 21, 22, 23, 7]
SLOT_ACTIONS = list(range(25, 33))
_SLOT_WEAPON = ["pé de cabra", "faca", "coltsemi", "revólver", "espingarda", "carabina", "Tommy gun", "lightning gun"]
SPECIAL_LABELS = {WHEEL: "Roda de armas (segurar)", SHOT: "Print da tela", LAMP: "Lanterna"}


def label(target: str) -> str:
    if target in SPECIAL_LABELS:
        return SPECIAL_LABELS[target]
    b = C.parse_bind(target)
    if b.kind == "b" and b.n in SLOT_ACTIONS:
        return f"Arma {b.n - 24}: {_SLOT_WEAPON[b.n - 25]}"
    return C.describe_bind(b)


def norm(text: str) -> str:
    return C.format_bind(C.parse_bind(text))


def ini_key(phys: str, hand: str) -> str:
    if str(hand).upper() == "L" and phys in ("LTrig", "RTrig"):
        return "RTrig" if phys == "LTrig" else "LTrig"
    return phys


def slot_key(phys: str, hold: bool, hand: str) -> str:
    return ini_key(phys, hand) + ("_Hold" if hold else "")


def slot_label(phys: str, hold: bool, vals: dict | None = None) -> str:
    s = NAMES[phys] + (" (segurar)" if hold else "")
    if vals is not None and not hold and vals.get("WeaponWheel") == phys:
        s += " (cenas e menus)"
    return s


def slots_for(target: str) -> list[tuple[str, bool]]:
    """Slots que aceitam o alvo, na ordem da lista."""
    if target in SPECIAL_KEY:
        return [(p, False) for p in SPECIAL_BUTTONS[target]]
    return [(p, False) for p in PHYSICAL] + [(p, True) for p in HOLD_BUTTONS]


def assigned(vals: dict, hand: str) -> dict[str, list[tuple[str, bool]]]:
    out: dict[str, list[tuple[str, bool]]] = {}
    for target, key in SPECIAL_KEY.items():
        p = vals.get(key, "")
        if p in NAMES:
            out.setdefault(target, []).append((p, False))
    for p, hold in slots_for("b0"):
        if hold and vals.get("WeaponWheel") == p:
            continue  # o mod ignora o _Hold no botao da roda
        t = norm(vals.get(slot_key(p, hold, hand), ""))
        if t:
            out.setdefault(t, []).append((p, hold))
    return out


def assign(vals: dict, hand: str, target: str, phys: str, hold: bool = False) -> tuple[dict, list[str]]:
    """(chaves a gravar, avisos do que saiu do botao)."""
    if (phys, hold) not in slots_for(target):
        raise ValueError(f"{label(target)} não pode ficar em {slot_label(phys, hold)}")
    ch: dict[str, str] = {}
    warn: list[str] = []

    def lost(what: str, where: str):
        warn.append(f"{where}: saiu de “{what}”.")

    def clear(key: str):
        old = norm(vals.get(key, ""))
        if old:
            ch[key] = ""
            p, h = (key[:-5], True) if key.endswith("_Hold") else (key, False)
            lost(label(old), slot_label(ini_key(p, hand), h))

    def drop_special(t: str):
        if vals.get(SPECIAL_KEY[t]) == phys:
            ch[SPECIAL_KEY[t]] = ""
            lost(SPECIAL_LABELS[t], NAMES[phys])

    key = slot_key(phys, hold, hand)
    if target == WHEEL:
        # o toque no botao da roda ja pula a cena: o destino dele (cenas e menus) passa a ser pular cena
        old = norm(vals.get(key, ""))
        if old != SKIP:
            ch[key] = SKIP
            if old:
                lost(label(old), NAMES[phys])
        if phys in HOLD_BUTTONS:
            clear(slot_key(phys, True, hand))
        drop_special(SHOT)
        drop_special(LAMP)
        ch[SPECIAL_KEY[WHEEL]] = phys
    elif target in SPECIAL_KEY:
        # print e lanterna disparam no aperto: ocupam o botao inteiro
        clear(key)
        if phys in HOLD_BUTTONS:
            clear(slot_key(phys, True, hand))
        for t in SPECIAL_KEY:
            if t != target:
                drop_special(t)
        ch[SPECIAL_KEY[target]] = phys
    else:
        target = norm(target)
        old = norm(vals.get(key, ""))
        if old and old != target:
            lost(label(old), slot_label(phys, hold))
        ch[key] = target
        drop_special(SHOT)
        drop_special(LAMP)
        if hold or target != SKIP:
            drop_special(WHEEL)
    if phys in HOLD_BUTTONS:
        after = {**vals, **ch}
        tap = norm(after.get(ini_key(phys, hand), ""))
        if tap and norm(after.get(slot_key(phys, True, hand), "")) and after.get("WeaponWheel") != phys:
            warn.append(f"{NAMES[phys]}: o toque (“{label(tap)}”) passa a disparar ao soltar, como um pulso curto; "
                        "ação que precisa ficar apertada (correr, mirar, inclinar) não funciona nele.")
    return ch, warn


def pulse_tap(vals: dict, hand: str, phys: str, hold: bool) -> bool:
    """True se o toque deste botao virou pulso (o botao tem acao de segurar)."""
    return (not hold and phys in HOLD_BUTTONS and vals.get("WeaponWheel") != phys
            and bool(norm(vals.get(slot_key(phys, True, hand), ""))))


def unassign(hand: str, target: str, phys: str, hold: bool = False) -> dict:
    if target in SPECIAL_KEY:
        return {SPECIAL_KEY[target]: ""}
    return {slot_key(phys, hold, hand): ""}
