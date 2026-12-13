"""Restaurar padrao, backups e perfis (sem Qt)."""
from __future__ import annotations

import json
import os
import re
import shutil
from datetime import datetime
from pathlib import Path

from .inifile import IniFile
from .model import Schema

DEFAULT_INI = Path(__file__).with_name("default.ini")
KEEP_SECTIONS = ("ArmsGrip",)
KEEP_KEYS = (("VR", "EyeOffsetCm"),)
_BAK = re.compile(r"^cocvr\.ini\.bak-\d{8}-\d{6}(-\d+)?$")


def default_text() -> str:
    return DEFAULT_INI.read_bytes().decode("utf-8", errors="surrogateescape")


# -- backups -----------------------------------------------------------------
def make_backup(ini_path) -> Path:
    p = Path(ini_path)
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    dst = p.with_name(f"{p.name}.bak-{stamp}")
    n = 1
    while dst.exists():
        dst = p.with_name(f"{p.name}.bak-{stamp}-{n}")
        n += 1
    shutil.copy2(p, dst)
    return dst


def list_backups(ini_path) -> list[Path]:
    """Mais recente primeiro."""
    p = Path(ini_path)
    out = [f for f in p.parent.glob(p.name + ".bak-*") if _BAK.match(f.name)]
    return sorted(out, key=lambda f: f.name, reverse=True)


def restore_backup(ini_path, backup) -> Path:
    """Devolve o ini exatamente como no backup. Antes guarda o atual em outro backup."""
    p = Path(ini_path)
    saved = make_backup(p) if p.exists() else None
    tmp = p.with_name(p.name + ".tmp")
    tmp.write_bytes(Path(backup).read_bytes())
    tmp.replace(p)
    return saved


# -- restaurar padrao ----------------------------------------------------------
def build_default(current: IniFile | None, keep_user: bool) -> IniFile:
    """Ini padrao embutido; com keep_user, reaplica [ArmsGrip] e EyeOffsetCm do atual."""
    text = default_text()
    ini = IniFile(text, "\r\n" if "\r\n" in text else "\n")
    if keep_user and current is not None:
        for sec, k, v in current.items():
            if sec.lower() in (s.lower() for s in KEEP_SECTIONS) or any(
                    sec.lower() == s.lower() and k.lower() == kk.lower() for s, kk in KEEP_KEYS):
                ini.set(sec, k, v)
    return ini


def reset_global(ini_path, keep_user: bool = True) -> Path:
    """Grava backup e deixa o ini igual ao padrao embutido. Devolve o backup."""
    p = Path(ini_path)
    bak = make_backup(p) if p.exists() else None
    cur = IniFile.load(p) if p.exists() else None
    build_default(cur, keep_user).save(p)
    return bak


# -- perfis --------------------------------------------------------------------
def profiles_dir() -> Path:
    base = os.environ.get("APPDATA") or str(Path.home())
    return Path(base) / "cocvr-config" / "profiles"


def _safe(name: str) -> str:
    s = re.sub(r'[<>:"/\\|?*\x00-\x1f]', "_", name.strip()).strip(". ")
    if not s:
        raise ValueError("nome de perfil vazio")
    return s


def default_profile(schema: Schema) -> dict[str, str]:
    return {e.id: e.format(e.parse(str(e.default))) if e.type != "str" else str(e.default)
            for e in schema.entries if not e.d.get("pattern")}


def save_profile(name: str, values: dict[str, str], folder=None) -> Path:
    d = Path(folder) if folder else profiles_dir()
    d.mkdir(parents=True, exist_ok=True)
    p = d / (_safe(name) + ".json")
    p.write_text(json.dumps({"name": name.strip(), "values": values}, ensure_ascii=False, indent=1),
                 encoding="utf-8")
    return p


def list_profiles(folder=None) -> list[str]:
    d = Path(folder) if folder else profiles_dir()
    return sorted(f.stem for f in d.glob("*.json")) if d.is_dir() else []


def load_profile(name: str, folder=None) -> dict[str, str]:
    d = Path(folder) if folder else profiles_dir()
    return json.loads((d / (_safe(name) + ".json")).read_text(encoding="utf-8"))["values"]


def delete_profile(name: str, folder=None) -> None:
    d = Path(folder) if folder else profiles_dir()
    (d / (_safe(name) + ".json")).unlink(missing_ok=True)
