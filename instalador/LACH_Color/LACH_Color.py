# LACH Color - Control Surface script para Ableton Live 11 / 12.
# Colorea pistas (y sus clips) automaticamente segun el nombre.
import os

from _Framework.ControlSurface import ControlSurface

from .matcher import load_rules, load_options, match, numbered_name, is_command

CONFIG = os.path.join(os.path.dirname(os.path.abspath(__file__)), "colores.txt")


class LACH_Color(ControlSurface):

    def __init__(self, c_instance):
        ControlSurface.__init__(self, c_instance)
        self._rules = []
        self._numerar_siempre = False
        self._config_mtime = None
        self._snapped = {}       # color HEX -> color real que Ableton usa
        self._bound = []         # (objeto, nombre_listener, funcion)
        self._pending = False
        self._load_config()
        self.song().add_tracks_listener(self._request_update)
        self._request_update()
        self.log_message("LACH Color: listo (%d categorias)" % len(self._rules))

    # ---------- configuracion ----------
    def _load_config(self):
        try:
            mtime = os.path.getmtime(CONFIG)
            if mtime != self._config_mtime:
                self._rules = load_rules(CONFIG)
                opts = load_options(CONFIG)
                self._numerar_siempre = opts.get("numerar siempre", "no") in ("si", "yes", "1")
                self._config_mtime = mtime
                self._snapped = {}
        except Exception as e:
            self.log_message("LACH Color: no pude leer colores.txt: %s" % e)

    # ---------- listeners ----------
    def _request_update(self, *args):
        # Live no deja cambiar cosas dentro de una notificacion: se agenda.
        if not self._pending:
            self._pending = True
            self.schedule_message(1, self._update)

    def _bind(self, obj, name):
        try:
            if not getattr(obj, "%s_has_listener" % name)(self._request_update):
                getattr(obj, "add_%s_listener" % name)(self._request_update)
                self._bound.append((obj, name))
        except Exception:
            pass

    def _unbind_all(self):
        for obj, name in self._bound:
            try:
                if getattr(obj, "%s_has_listener" % name)(self._request_update):
                    getattr(obj, "remove_%s_listener" % name)(self._request_update)
            except Exception:
                pass
        self._bound = []

    # ---------- coloreado ----------
    def _clips_of(self, track):
        clips = []
        try:
            for slot in track.clip_slots:
                self._bind(slot, "has_clip")
                if slot.has_clip:
                    clips.append(slot.clip)
        except Exception:
            pass
        try:
            self._bind(track, "arrangement_clips")
            clips.extend(list(track.arrangement_clips))
        except Exception:
            pass
        return clips

    def _set_color(self, obj, color):
        kind, value = color
        if kind == "index":
            if obj.color_index != value:
                obj.color_index = value
            return
        rgb = value
        target = self._snapped.get(rgb)
        if target is not None and obj.color == target:
            return
        obj.color = rgb
        self._snapped[rgb] = obj.color

    def _update(self):
        self._pending = False
        self._load_config()
        self._unbind_all()
        tracks = list(self.song().tracks)
        command = [i for i, t in enumerate(tracks) if is_command(t.name)]
        if command:
            self._number_all(tracks, command)
            return
        if self._numerar_siempre:
            self._number_all(tracks, [])
        for track in tracks:
            try:
                self._color_track(track)
            except Exception as e:
                self.log_message("LACH Color: error en pista: %s" % e)

    def _number_all(self, tracks, command):
        # Pone '#' delante del nombre para que Ableton muestre el numero de canal.
        position = 0
        for i, track in enumerate(tracks):
            if i in command:
                continue
            position += 1
            try:
                new = numbered_name(track.name, position)
                if new is not None:
                    track.name = new
            except Exception as e:
                self.log_message("LACH Color: no pude numerar: %s" % e)
        # Borra la pista auxiliar "NUMERAR" (de la ultima a la primera).
        for i in reversed(command):
            try:
                if len(self.song().tracks) > 1:
                    self.song().delete_track(i)
                else:
                    tracks[i].name = "#"
            except Exception as e:
                self.log_message("LACH Color: no pude borrar NUMERAR: %s" % e)
        if command:
            self._request_update()

    def _color_track(self, track):
        self._bind(track, "name")
        clips = self._clips_of(track)
        rule = match(track.name, self._rules)

        clip_rules = []
        for clip in clips:
            self._bind(clip, "name")
            clip_rules.append(match(clip.name, self._rules))

        # Si el nombre de la pista no dice nada, se decide por los clips.
        if rule is None:
            counts = {}
            for r in clip_rules:
                if r is not None:
                    counts[r] = counts.get(r, 0) + 1
            if counts:
                rule = max(counts, key=lambda r: counts[r])

        if rule is not None:
            self._set_color(track, rule.color)

        # Si la pista ya tiene grupo, sus clips van del mismo color.
        for clip, r in zip(clips, clip_rules):
            r = rule or r
            if r is not None:
                try:
                    self._set_color(clip, r.color)
                except Exception:
                    pass

    def disconnect(self):
        self._unbind_all()
        try:
            self.song().remove_tracks_listener(self._request_update)
        except Exception:
            pass
        ControlSurface.disconnect(self)
