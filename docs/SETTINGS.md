# Settings

The launcher keeps them in `sdmc:/switch/bo3-nx2/.env`, one `NAME=value` a line. A line that is not there means the default.
Lines the launcher does not know stay as they are, so the ones under "By hand" can be added there.

| In the launcher | Line | Values |
|---|---|---|
| Player name | `MW2_NAME` | up to 15 letters |
| Unlock everything | `MW2_UNLOCK_ALL` | `1` |
| Buttons | `MW2_BUTTONS` | `positions`: where the Xbox's are |
| Play with | `MW2_NETWORK` | `none`, `lan`, `server` |
| Relay server, password | `MW2_SERVER`, `MW2_SERVER_PASSWORD` | `host:port` |
| Resolution | `MW2_SCALE` | none: 720p; `2`: drawn at 2560x1440, shown at 1080p |
| Zombies players | `MW2_SPLIT` | none: one; `2`, `3`, `4`: split screen, with `bin/bo3zm2.nro` or `bin/bo3zm4.nro`. A line beginning `P2_`, `P3_` or `P4_` is that player's alone (`P2_MW2_NAME=Ana`) |
| Picture | `MW2_PICTURE` | none: enhanced; `original` |
| Edge smoothing | `MW2_FXAA` | `1` |
| Dynamic resolution | `MW2_SCENE_DYNAMIC` | none: the 3D scene is drawn smaller while the graphics chip is late; `0`: always whole |
| Multiplayer shadows | `MW2_SHADOWS_FINE` | none: the sun's shadow maps at the game's own size, whatever the resolution; `1`: at the scene's scale |
| Multisampling | `MW2_NO_MSAA` | none: off; `0`: on |
| Frame rate limit | `MW2_FPS_LIMIT` | `60`, `30` |
| Frame rate counter | `MW2_SHOW_FPS` | `1` |
| Log | `BO3NX_LOG` | none: on; `2`: detailed; `0`: off |

## By hand

For finding a fault: each turns one part off. If a problem goes away with one, say which in the report.

| Line | Turns off |
|---|---|
| `MW2_COMPRESS=0` | surfaces with memory of their own, which the driver compresses |
| `MW2_SCENE_CLEAR=0` | the scene's clearing rectangle made a real clear |
| `MW2_UNREAD_RESOLVES=0` | leaving out copies nobody reads |
| `MW2_FRONT_DIRECT=0` | drawing the finished picture without its last copy |
| `MW2_FRAME_WINDOW=0` | colour table, edge smoothing and scaling in one step |
| `MW2_COPY_DRAWN=0` | copies made by drawing: the copy engine makes them |
| `MW2_FINE_TEXTURES=0` | a converted map's full-size textures |
| `MW2_MOVIE_COPY=0` | the fix for the menu film's green squares |
| `MW2_KINO=0` | converted maps in `game/mods/maps` |

The Enhanced picture's parts, each on its own. A line here wins over the launcher's Picture:

| Line | |
|---|---|
| `MW2_AMBIENT` | shade where surfaces meet: `0` or `1`; `2` shows the shade alone |
| `MW2_AMBIENT_DARK`, `MW2_AMBIENT_RADIUS` | how dark (2.2) and how far it reaches, in the game's units (42) |
| `MW2_ANISOTROPY` | texture filtering, `1`, `2`, `4`, `8` or `16` |
| `MW2_CLARITY` | detail, contrast and colour in the last step, `0` to `100`. Needs Edge smoothing |
