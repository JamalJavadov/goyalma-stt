# dmgbuild settings: branded window, app on the left, Applications on the right
import os.path
import unicodedata
app = defines["app"]  # noqa: F821
format = "ULFO"
filesystem = "HFS+"
files = [app]
symlinks = {"Applications": "/Applications"}
icon = os.path.join(app, "Contents/Resources/AppIcon.icns")
# HFS+ stores names decomposed (o + ¨); the position must use the same spelling.
icon_locations = {unicodedata.normalize("NFD", os.path.basename(app)): (170, 192), "Applications": (490, 192)}
background = "build/dmg.tiff"
show_status_bar = show_tab_view = show_toolbar = show_pathbar = show_sidebar = False
window_rect = ((200, 160), (660, 448))
default_view = "icon-view"
text_size = 13
icon_size = 104
