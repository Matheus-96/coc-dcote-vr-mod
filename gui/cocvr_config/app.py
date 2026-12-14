"""Janela de configuracao do cocvr (PySide6)."""
from __future__ import annotations

import sys
from pathlib import Path

from PySide6.QtCore import Qt, QSettings
from PySide6.QtGui import QFont
from PySide6.QtWidgets import (QApplication, QCheckBox, QComboBox, QDoubleSpinBox, QFileDialog, QFormLayout,
                               QHBoxLayout, QLabel, QLineEdit, QMainWindow, QMessageBox, QPushButton, QScrollArea,
                               QSlider, QSpinBox, QTabWidget, QToolButton, QVBoxLayout, QWidget, QInputDialog)

from . import actions, controls, restore
from .actionpanel import ActionPanel
from .widgets import BindEditor, ColorSwatch, ConeView, HandSelector, KeyCapture

from .inifile import IniFile
from .model import Entry, Schema, find_ini, game_running

def is_bind(e: Entry) -> bool:
    return e.section == "Controls" and (e.key in controls.BUTTON_KEYS or e.key.endswith("_Hold"))


def in_panel(e: Entry) -> bool:
    """Editada pelo painel de acoes (o Field existe como modelo, sem linha propria)."""
    return e.key in actions.KEYS and e.section in ("Controls", "VR", "Light")


class Field:
    """Liga uma entrada do esquema a um widget."""

    def __init__(self, e: Entry, on_change):
        self.e = e
        self.on_change = on_change
        self.label = QLabel()
        self.row = QWidget()
        h = QHBoxLayout(self.row)
        h.setContentsMargins(0, 0, 0, 0)
        t = "bind" if is_bind(e) else "hand" if e.id == "Arms.Hand" else e.type
        self.kind = t
        if t == "bool":
            self.w = QCheckBox()
            self.w.toggled.connect(self._changed)
            h.addWidget(self.w)
        elif t in ("int", "float"):
            self.w = QDoubleSpinBox() if t == "float" else QSpinBox()
            self.w.setRange(e.min, e.max)
            if t == "float":
                self.w.setDecimals(2)
            self.w.setSuffix(f" {e.d['unit']}" if e.d.get("unit") else "")
            self.w.setMinimumWidth(110)
            self.w.valueChanged.connect(self._changed)
            if e.max - e.min <= 100000:
                self.slider = QSlider(Qt.Horizontal)
                scale = 100 if t == "float" else 1
                self.scale = scale
                self.slider.setRange(int(e.min * scale), int(e.max * scale))
                self.slider.valueChanged.connect(lambda v: self.w.setValue(v / self.scale if t == "float" else v))
                self.w.valueChanged.connect(lambda v: self._sync_slider(v))
                h.addWidget(self.slider, 1)
            h.addWidget(self.w)
        elif t == "choice":
            self.w = QComboBox()
            for val, txt in e.options:
                self.w.addItem(txt, val)
            self.w.currentIndexChanged.connect(self._changed)
            h.addWidget(self.w)
        elif t == "vk":
            self.w = KeyCapture("vk")
            self.w.valueChanged.connect(self._changed)
            h.addWidget(self.w)
            clear = QToolButton()
            clear.setText("✕")
            clear.setToolTip("Sem tecla")
            clear.clicked.connect(lambda: (self.w.setValue(0), self._changed()))
            h.addWidget(clear)
        elif t == "hand":
            self.w = HandSelector()
            self.w.valueChanged.connect(self._changed)
            h.addWidget(self.w)
        elif t == "bind":
            self.w = BindEditor()
            self.w.valueChanged.connect(self._changed)
            h.addWidget(self.w)
        else:
            self.w = QLineEdit()
            self.w.textChanged.connect(self._changed)
            h.addWidget(self.w)
        self.reset_btn = QToolButton()
        self.reset_btn.setText("↺")
        self.reset_btn.setToolTip("Restaurar o padrão deste campo")
        self.reset_btn.clicked.connect(self.reset)
        h.addWidget(self.reset_btn)
        tip = e.d["tip"] + (f"\nPadrão: {self._default_text()}" if e.type != "str" or e.default != "" else "")
        for x in (self.label, self.w, self.row):
            x.setToolTip(tip)
        self.base = ""
        self.set_value(e.default)
        self.base = self.value_text()

    def reset(self):
        self.set_value(self.e.default)
        self.on_change()

    def set_text(self, text: str):
        """Define o valor a partir de texto de ini/perfil."""
        self.set_value(self.e.parse(text))
        self.on_change()

    def _default_text(self):
        d = self.e.default
        if self.e.type == "bool":
            return "ligado" if d else "desligado"
        return str(d)

    def _sync_slider(self, v):
        if hasattr(self, "slider"):
            self.slider.blockSignals(True)
            self.slider.setValue(int(round(v * self.scale)))
            self.slider.blockSignals(False)

    def _changed(self, *_):
        self.on_change()

    def set_value(self, v):
        w, t = self.w, self.kind
        w.blockSignals(True)
        if t == "bool":
            w.setChecked(bool(v))
        elif t in ("int", "float"):
            w.setValue(v)
            self._sync_slider(v)
        elif t == "choice":
            i = w.findData(str(v))
            w.setCurrentIndex(max(i, 0))
        elif t == "vk":
            w.setValue(int(v))
        elif t in ("bind", "hand"):
            w.setValue(str(v))
        else:
            w.setText(str(v))
        w.blockSignals(False)

    def value(self):
        w, t = self.w, self.kind
        if t == "bool":
            return int(w.isChecked())
        if t in ("int", "float"):
            return w.value()
        if t == "choice":
            return w.currentData()
        if t in ("vk", "bind", "hand"):
            return w.value()
        return w.text().strip()

    def value_text(self) -> str:
        return self.e.format(self.value())

    def refresh_state(self, enabled: bool, why: str):
        self.row.setEnabled(enabled)
        self.label.setEnabled(enabled)
        non_default = not self.e.is_default(self.value())
        self.reset_btn.setEnabled(non_default)
        name = self.e.d["label"] + (f" ({self.e.d['unit']})" if False else "")
        self.label.setText(f"{name} (?)" + ("  ●" if non_default else ""))
        f = QFont(self.label.font())
        f.setBold(non_default)
        self.label.setFont(f)
        self.label.setStyleSheet("color:#b35c00;" if non_default and enabled else "")
        base = self.e.d["tip"] + (f"\nPadrão: {self._default_text()}" if self.e.default != "" else "")
        tip = base if enabled else f"{why}\n\n{base}"
        for x in (self.label, self.w, self.row):
            x.setToolTip(tip)


class Window(QMainWindow):
    def __init__(self, ini_path: Path | None = None):
        super().__init__()
        self.setWindowTitle("cocvr — Configuração")
        self.resize(760, 640)
        self.schema = Schema()
        self.path = ini_path
        self.ini: IniFile | None = None
        self.mtime = 0.0
        self.fields: dict[str, Field] = {}
        self.extra: dict[str, str] = {}  # chaves de padrao (ex.: W252) mostradas so no log
        self.settings = QSettings("coc-vr", "cocvr-config")

        root = QWidget()
        self.setCentralWidget(root)
        v = QVBoxLayout(root)
        top = QHBoxLayout()
        self.path_lbl = QLabel()
        self.path_lbl.setTextInteractionFlags(Qt.TextSelectableByMouse)
        b = QPushButton("Procurar…")
        b.clicked.connect(self.browse)
        top.addWidget(QLabel("Arquivo:"))
        top.addWidget(self.path_lbl, 1)
        top.addWidget(b)
        v.addLayout(top)

        self.tabs = QTabWidget()
        v.addWidget(self.tabs, 1)
        for tab in self.schema.tabs:
            page = QWidget()
            form = QFormLayout(page)
            form.setLabelAlignment(Qt.AlignLeft)
            if tab == "Lanterna":
                self.cone = ConeView()
                self.swatch = ColorSwatch()
                form.addRow(self.cone)
                form.addRow(QLabel("Cor do feixe:"), self.swatch)
            if tab == "Controles":
                self.panel = ActionPanel(self.panel_values, lambda: int(self.fields["Controls.HoldMs"].value()))
                self.panel.changed.connect(self.panel_change)
                form.addRow(self.panel)
            for e in self.schema.tab_entries(tab):
                if e.type == "str" and e.d.get("pattern"):
                    continue  # chaves por padrao (W<ID>) ficam so no ini
                f = Field(e, self.refresh)
                self.fields[e.id] = f
                if not in_panel(e):
                    form.addRow(f.label, f.row)
            sa = QScrollArea()
            sa.setWidgetResizable(True)
            sa.setWidget(page)
            self.tabs.addTab(sa, tab)

        bot = QHBoxLayout()
        self.status = QLabel()
        self.apply_btn = QPushButton("Aplicar")
        self.apply_btn.clicked.connect(self.apply)
        self.revert_btn = QPushButton("Descartar")
        self.revert_btn.clicked.connect(self.load)
        self.keep_chk = QCheckBox("Manter meu ajuste de armas ([ArmsGrip]) e altura dos olhos")
        self.keep_chk.setChecked(True)
        self.reset_tab_btn = QPushButton("Restaurar aba")
        self.reset_tab_btn.clicked.connect(self.reset_tab)
        self.reset_all_btn = QPushButton("Restaurar tudo")
        self.reset_all_btn.clicked.connect(self.reset_all)
        keep_row = QHBoxLayout()
        keep_row.addWidget(self.keep_chk, 1)
        keep_row.addWidget(self.reset_tab_btn)
        keep_row.addWidget(self.reset_all_btn)
        v.addLayout(keep_row)
        bot.addWidget(self.status, 1)
        bot.addWidget(self.revert_btn)
        bot.addWidget(self.apply_btn)
        v.addLayout(bot)

        self._build_menus()
        if self.path is None:
            s = self.settings.value("ini")
            self.path = Path(s) if s and Path(s).is_file() else find_ini()
        if self.path is None:
            self.browse()
        self.load()
        QApplication.instance().applicationStateChanged.connect(self._state)

    # -- painel de acoes -------------------------------------------------------
    def _panel_fields(self) -> dict[str, "Field"]:
        return {f.e.key: f for f in self.fields.values() if in_panel(f.e)}

    def panel_values(self):
        return {k: f.value_text() for k, f in self._panel_fields().items()}, self.fields["Arms.Hand"].value()

    def panel_change(self, changes: dict, warnings: list):
        by_key = self._panel_fields()
        for k, v in changes.items():
            by_key[k].set_value(v)
        self.refresh()
        self.status.setText(" ".join(warnings) if warnings else "")

    # -- arquivo ---------------------------------------------------------------
    def browse(self):
        p, _ = QFileDialog.getOpenFileName(self, "Escolha o cocvr.ini", str(self.path.parent if self.path else ""),
                                           "cocvr.ini (cocvr.ini);;INI (*.ini)")
        if p:
            self.path = Path(p)
            self.settings.setValue("ini", p)
            self.load()

    def load(self):
        if not self.path or not self.path.is_file():
            self.path_lbl.setText("(ini não encontrado — use Procurar)")
            self.apply_btn.setEnabled(False)
            return
        self.ini = IniFile.load(self.path)
        self.mtime = self.path.stat().st_mtime
        self.path_lbl.setText(str(self.path))
        for f in self.fields.values():
            raw = self.ini.get(f.e.section, f.e.key)
            f.set_value(f.e.parse(raw) if raw is not None else f.e.default)
            f.base = f.value_text()
        self.apply_btn.setEnabled(True)
        self.refresh()
        self.status.setText("Carregado.")

    def _state(self, st):
        if st != Qt.ApplicationActive or not self.path or not self.path.is_file():
            return
        if self.path.stat().st_mtime == self.mtime:
            return
        if self.dirty():
            self.status.setText("O ini mudou no disco; há alterações não aplicadas (Descartar para reler).")
            return
        self.load()
        self.status.setText("Ini alterado no disco: relido.")

    # -- restaurar / backups / perfis ----------------------------------------
    def reset_tab(self):
        tab = self.schema.tabs[self.tabs.currentIndex()]
        r = QMessageBox.question(self, "Restaurar aba", f"Restaurar todos os campos da aba “{tab}” ao padrão? "
                                 "(Vale depois de Aplicar.)")
        if r != QMessageBox.Yes:
            return
        for e in self.schema.tab_entries(tab):
            if e.id in self.fields:
                self.fields[e.id].set_value(e.default)
        self.refresh()

    def reset_all(self):
        if not self.path or not self.path.is_file():
            return
        r = QMessageBox.question(self, "Restaurar tudo",
                                 "Restaurar o ini inteiro ao padrão (inclusive comentários)? Uma cópia de segurança "
                                 "é gravada antes. Alterações não aplicadas serão perdidas.")
        if r != QMessageBox.Yes:
            return
        try:
            bak = restore.reset_global(self.path, self.keep_chk.isChecked())
        except OSError as ex:
            QMessageBox.critical(self, "Erro ao restaurar", str(ex))
            return
        self.load()
        self.status.setText(f"Padrão restaurado. Backup: {bak.name if bak else '-'}")

    def _build_menus(self):
        mb = self.menuBar()
        self.backups_menu = mb.addMenu("Backups")
        self.backups_menu.aboutToShow.connect(self._fill_backups)
        self.profiles_menu = mb.addMenu("Perfis")
        self.profiles_menu.aboutToShow.connect(self._fill_profiles)

    def _fill_backups(self):
        m = self.backups_menu
        m.clear()
        baks = restore.list_backups(self.path) if self.path else []
        if not baks:
            m.addAction("(nenhum backup)").setEnabled(False)
        for b in baks:
            m.addAction(b.name, lambda b=b: self.restore_backup(b))

    def restore_backup(self, bak: Path):
        r = QMessageBox.question(self, "Restaurar backup", f"Voltar o ini para {bak.name}? "
                                 "O ini atual será guardado em outro backup.")
        if r != QMessageBox.Yes:
            return
        try:
            restore.restore_backup(self.path, bak)
        except OSError as ex:
            QMessageBox.critical(self, "Erro ao restaurar", str(ex))
            return
        self.load()
        self.status.setText(f"Backup restaurado: {bak.name}")

    def _fill_profiles(self):
        m = self.profiles_menu
        m.clear()
        m.addAction("Salvar perfil atual…", self.save_profile)
        m.addSeparator()
        m.addAction("Padrão", lambda: self.apply_profile(restore.default_profile(self.schema)))
        for n in restore.list_profiles(self.profiles_folder):
            sub = m.addMenu(n)
            sub.addAction("Carregar", lambda n=n: self.apply_profile(restore.load_profile(n, self.profiles_folder)))
            sub.addAction("Apagar", lambda n=n: self.delete_profile(n))

    profiles_folder = None  # None = pasta padrao do usuario

    def current_profile(self) -> dict[str, str]:
        return {i: f.value_text() for i, f in self.fields.items()}

    def apply_profile(self, values: dict[str, str]):
        for i, txt in values.items():
            if i in self.fields:
                self.fields[i].set_value(self.fields[i].e.parse(txt))
        self.refresh()
        self.status.setText("Perfil carregado; clique em Aplicar para gravar.")

    def save_profile(self):
        name, ok = QInputDialog.getText(self, "Salvar perfil", "Nome do perfil:")
        if ok and name.strip():
            try:
                restore.save_profile(name, self.current_profile(), self.profiles_folder)
            except (OSError, ValueError) as ex:
                QMessageBox.critical(self, "Erro ao salvar perfil", str(ex))
                return
            self.status.setText(f"Perfil “{name.strip()}” salvo.")

    def delete_profile(self, name: str):
        if QMessageBox.question(self, "Apagar perfil", f"Apagar o perfil “{name}”?") == QMessageBox.Yes:
            restore.delete_profile(name, self.profiles_folder)

    # -- estado ---------------------------------------------------------------
    def values(self) -> dict:
        return {i: f.value() for i, f in self.fields.items()}

    def dirty(self) -> list[Field]:
        return [f for f in self.fields.values() if f.value_text() != f.base]

    def refresh(self):
        vals = self.values()
        for f in self.fields.values():
            ok, why = self.schema.dep_state(f.e, vals)
            f.refresh_state(ok, why)
        if hasattr(self, "panel") and "Controls.HoldMs" in self.fields and "Light.LanternButton" in self.fields:
            self.panel.setEnabled(bool(self.fields["Controls.Enable"].value()))
            self.panel.render()
        if hasattr(self, "cone"):
            self.cone.setCone(vals["Light.ConeInDeg"], vals["Light.ConeOutDeg"], vals["Light.RangeM"])
            self.cone.setBeam(vals["Light.BeamR"], vals["Light.BeamG"], vals["Light.BeamB"])
            self.swatch.set_rgb(vals["Light.BeamR"], vals["Light.BeamG"], vals["Light.BeamB"])
        n = len(self.dirty())
        self.setWindowTitle("cocvr — Configuração" + (f" ({n} alterações)" if n else ""))

    def apply(self):
        if not self.ini:
            return
        if game_running():
            r = QMessageBox.question(self, "Jogo aberto",
                                     "O jogo está aberto. Ele só lê o ini ao iniciar (algumas teclas relêem em jogo). "
                                     "Gravar mesmo assim?")
            if r != QMessageBox.Yes:
                return
        if self.path.stat().st_mtime != self.mtime:  # mudou desde a leitura: reaplica sobre a versao atual
            fresh = IniFile.load(self.path)
        else:
            fresh = self.ini
        for f in self.dirty():
            fresh.set(f.e.section, f.e.key, f.value_text())
        try:
            fresh.save(self.path)
        except OSError as ex:
            QMessageBox.critical(self, "Erro ao gravar", str(ex))
            return
        self.load()
        self.status.setText("Gravado. Reinicie o jogo para valer.")


def main():
    app = QApplication(sys.argv)
    w = Window(Path(sys.argv[1]) if len(sys.argv) > 1 else None)
    w.show()
    sys.exit(app.exec())
