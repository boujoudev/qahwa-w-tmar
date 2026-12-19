# Qahwa w Tmar — how it works

One section per phase. For each technique: **what** it is, **why** we need it, and **where** it is in the code.

## Build & run
```
brew install glfw glm assimp cmake
python3 tools/fetch_assets.py
cmake -B build && cmake --build build -j8
./build/projet
```
`fetch_assets.py` downloads the CC0 models/textures from Poly Haven (once).
`./build/projet --shot out.png [x y z yaw pitch [sunAzimuth]]` saves a screenshot after 120 frames and quits
(in the oasis, `y` is the height above the sand; the oasis is at z ≈ -3000).
Controls: mouse to look, WASD to move, SHIFT to go faster, SPACE/CTRL for up/down, TAB to free the mouse for the
Debug panel, ESC to quit. Walk through the glowing doorway (north side of the courtyard) to travel; T is a shortcut that
puts you in front of the other world's portal.
Test mode: `WALK=2 ./build/projet --shot out.png x y z yaw pitch` walks forward at 2 m/s (used to test crossings).
Other test switches (shot mode only): `GROUND=1` walks on the ground with collisions instead of flying, `CARRY=1` starts
with the basket in hand, `STORY=t` puts the dates on the meida as if it happened t seconds ago (`STORY=12` = full dusk),
`NOFX=1` turns the phase 7 effects off, `FX=abrs` keeps only some (a SSAO, b bloom, r god rays, s sand),
`VIEW=1/2/3` shows the SSAO / bloom / god-ray buffer alone. Vsync is off in shot mode, so `avg frame` is the real cost.

---

## Phase 1 — Setup

### Libraries (what each one does)
| Library | Role | Seen in |
|---|---|---|
| GLFW | window, OpenGL context, keyboard/mouse | TP 1, TP 7 |
| GLAD | loads the OpenGL 3+/4 functions | TP 3 |
| GLM | vectors/matrices (`translate`, `lookAt`, `perspective`) | TP 4 |
| Assimp | loads 3D model files (glTF, OBJ, FBX…) | new (TP 6 only mentioned it) |
| stb_image | loads PNG/JPG/HDR images | new (TP 8 used `.raw`) |
| Dear ImGui | debug panel with sliders/toggles | new |

### OpenGL 4.1 on macOS
A Mac supports at most OpenGL 4.1, and only as a **core, forward-compatible** context. That's why `main.cpp` sets
`GLFW_OPENGL_FORWARD_COMPAT`. Without it, macOS gives an old OpenGL 2.1 context. Shaders start with `#version 410 core`.

### Vertex format — `src/mesh.h`
`Vertex { position, normal, uv, tangent }` is the `STRVertex` from TP 5 with more attributes.
Each attribute gets a `glVertexAttribPointer(location, …, sizeof(Vertex), offsetof(Vertex, field))`, which is exactly the TP 5 code.
`Mesh` = VAO + VBO + IBO (TP 3 + TP 6), drawn with `glDrawElements`.
`makePlane` / `makeBox` build geometry **in code** (this is the "modélisation géométrique" part of the brief).

### Model loading — `src/model.cpp`
Assimp reads the file and gives us a **tree of nodes**. Every node has a transform relative to its parent, the same idea as
`glPushMatrix/glPopMatrix` in TP 2. We walk the tree, multiply the transforms, and bake them into the vertices.
`aiProcess_CalcTangentSpace` computes the tangents we will need for normal mapping.
Materials: glTF stores a **base colour** texture, a **normal map**, and an **ARM** texture (AO, Roughness, Metallic in the R, G, B channels).

### Textures — `src/texture.cpp`
The same steps as TP 8 (`glGenTextures`, `glBindTexture`, `glTexImage2D`, `glTexParameter`), plus:
- **Mipmaps** (`glGenerateMipmap`): pre-shrunk copies of the image. Far-away surfaces read a small copy, so there's no shimmering.
- **Anisotropic filtering**: keeps floor textures sharp when seen at a grazing angle.
- **sRGB**: colour images are stored "gamma encoded" (made brighter for screens). With `GL_SRGB8` the GPU decodes them back to
  real (linear) light values before we do lighting maths. Lighting must be computed in linear light. Phase 2 adds the matching encode at the end
  (gamma correction), which is why the basket still looks too dark right now.

### Camera — `src/camera.h`
TP 7's FreeFly camera + mouse look. The view direction is built from two angles:
`front = (cos(yaw)·cos(pitch), sin(pitch), sin(yaw)·cos(pitch))` and `View = lookAt(pos, pos + front, up)`.
Pitch is clamped to ±89° so the camera never flips over. Movement uses `speed × dt` (seconds since the last frame), so it moves
at the same speed at any FPS. TP 7 used a fixed step per frame instead.

### Shaders — `shaders/pbr.vert`
It outputs the world position `vPos` and the **TBN matrix** (tangent, bitangent, normal). The normal is transformed with
`transpose(inverse(Model))` (TP 9). TBN will rotate normal-map vectors into world space in phase 2.
Phase 1 used a `phong.frag` (TP 9 lighting). Phase 2 replaced it with `pbr.frag`.

---

## Phase 2 — Realistic lighting foundation

The rendering pipeline is now:
```
shadow pass ─▶ scene ──pbr.frag──▶ HDR texture (float) ──post.frag──▶ screen
                                  values can be > 1      exposure → tone map → gamma → FXAA
```

### PBR: physically based rendering — `shaders/pbr.frag`
TP 9's Phong adds `ambient + diffuse + specular` using numbers we picked by eye (`specIntens = 0.5`, `pow(…, 50)`).
PBR keeps the same structure (each light gives a diffuse part plus a specular part) but takes the amounts from physics, so one material
looks right under *any* light. Every material is described by 3 values:
- **albedo**: the base colour (what's left after the shine is removed)
- **roughness**: 0 = mirror-smooth (small sharp highlight), 1 = matte (wide, dim highlight)
- **metallic**: 0 = dielectric (plastic, wood, plaster), 1 = metal (gold, brass: coloured reflections, no diffuse)

The specular part is the **Cook-Torrance BRDF**: `D·G·F / (4·(N·V)·(N·L))`
- **D**, normal distribution (GGX): what fraction of the microscopic facets point in the right direction to reflect the light at the eye. This replaces Phong's `pow(…, shininess)`.
- **G**, geometry (Smith): facets shadowing each other on rough surfaces.
- **F**, Fresnel (Schlick): every surface reflects more at grazing angles (look across a table or a road and it gets shiny).
  `F0` = the reflectance when looking straight on: about 4% for non-metals, the albedo colour for metals.
- Energy conservation: light that is reflected (F) isn't diffused, so `kD = (1 − F)·(1 − metallic)`.

**The PBR chart (spheres):** left to right, roughness goes from 0.1 to 1. Top = gold (metal), bottom = red plastic.
The smooth metal looks dark: a mirror only shows what's *around* it, and there's no environment yet.
Phase 4 (image-based lighting) fixes that, which shows why IBL matters.

### Lights
- **Sun** (directional): parallel rays, the same direction everywhere, no falloff. Its colour is HDR (`4, 2.6, 1.6`): warm and strong at sunset.
- **Point lights** (lanterns): `radiance = color / distance²`, the physical **inverse-square law**. TP 9's light had no falloff.
- **Ambient** (hemisphere): sky colour from above, warm bounced ground colour from below, mixed by `N.y`. It's multiplied by **AO**
  (ambient occlusion from the ARM texture: crevices get less ambient light). Phase 4 replaces this with the real sky (IBL).

### Normal mapping — the TBN matrix
A **normal map** stores, per pixel, a slightly tilted normal, so a flat wall looks bumpy under light without extra triangles.
The texture stores vectors in *tangent space* (blue = straight out of the surface). We build the **TBN** matrix
(Tangent, Bitangent, Normal) in the vertex shader and compute `N = normalize(TBN × (texel × 2 − 1))` to bring it into world space.
Poly Haven gives both `nor_gl` and `nor_dx`. We use `nor_gl` (OpenGL convention: green = +Y).
Toggle **normal maps** in the panel and look at the sand and the floor at a grazing angle.

### Material textures
Each surface uses 3 textures from Poly Haven: `diff` (albedo, sRGB), `nor_gl` (normal), `arm` (AO / Roughness / Metallic).
When a mesh has no texture, we bind a 1×1 **fallback** (white, or a flat normal), and the factors (`baseColor`, `roughness`,
`metallic`) decide. This is the same "texture × factor" rule glTF uses.

### HDR rendering — `src/post.cpp`
A normal framebuffer stores 8 bits per channel, values 0..1. Real light doesn't stop at 1: the sun on white plaster is far
brighter than a shaded corner. We render into an **FBO** with a floating-point colour texture, so values keep going above 1.
(Phase 2 used `GL_RGBA16F` + 4× MSAA; phase 3 switched to `GL_R11F_G11F_B10F` + FXAA for speed, see Phase 3 → Performance.)

### Tone mapping + exposure — `shaders/post.frag`
The screen can only show 0..1, so HDR values must be squeezed into that range:
- **none**: anything above 1 is cut off, and bright areas burn to flat white
- **Reinhard** `c/(1+c)`: never burns, but looks greyish/flat
- **ACES filmic**: the curve used in film and games, with a soft roll-off in the highlights and rich contrast (the default)

**Exposure** multiplies the light before the curve, like a camera's exposure setting.

### Gamma correction
Screens don't show brightness linearly: pixel value 0.5 is displayed at about 22% brightness. Image files compensate by storing
brighter (gamma-encoded, sRGB) values. Rule: **do the lighting maths in linear light, then encode once at the end**:
`pow(c, 1/2.2)`. Input side: albedo textures are loaded as `GL_SRGB8`, so the GPU decodes them for free. Turn **gamma correction** off in the panel:
everything goes dark and too contrasty. That's what the phase 1 basket looked like.

### Full-screen pass — `shaders/fullscreen.vert`
Post-processing draws one triangle that covers the whole screen, built from `gl_VertexID` with no vertex buffer. Each pixel
of the screen then runs `post.frag` once.

---

## Phase 3 — The Casbah courtyard (west ed-dar)

### Layout — `src/scene.cpp`
Centre = origin. Patio 8 × 8 m with a fountain, surrounded by **arcades on two levels** (ground floor and an upper gallery
with a wooden balustrade), galleries 3 m deep, back walls at ±7 m, total height 7.6 m. The patio is open to the sky.
One side of the arcade is written once and **rotated 4 times** (`rotY(90·k)`) around the patio, the same idea as
building with transformations in TP 1–2. The north back wall (k = 2) is left without a door: the portal goes there in phase 5.

### Geometry built in code ("modélisation géométrique")
- **Parametric surface** `makeParametric(P(u,v))`: samples any function P(u,v) on a grid. Normal = `∂P/∂v × ∂P/∂u`,
  computed with finite differences, so we never write normals by hand.
- **Twisted columns**: a cylinder whose radius ripples with 8 flutes that rotate as they go up:
  `r = 0.12·(1 + 0.07·cos(8θ + 5y))`.
- **Lathe (surface of revolution)** `makeLathe(profile)`: a 2D profile (radius, height) turned around the Y axis. It's used for the fountain
  basin, the fountain's upper bowl and spout, the meida (low round table), and the brass tray (*s'nia*).
- **Horseshoe arch panel** `makeArchPanel`: the opening is a circle of radius R whose centre is *above* the base,
  so the arch is wider than its opening (the Moorish horseshoe shape). The front face is a strip of quads between the
  opening and the outer rectangle, with extra samples at the two top corners so they stay sharp. The *intrados* (inside of the arch)
  is a strip whose normals point to the arch centre.

### Procedural patterns — `shaders/pbr.frag`
No image file: the colour is **computed from the uv coordinates** in the fragment shader.
- **Zellige** (8-pointed star / *khatam*): the star = a square ∪ the same square rotated 45°. With signed distance functions:
  `sdStar = min(max(|x|,|y|) − a, (|x|+|y|)/√2 − a)`. Pixels where `|sd|` is small become grout lines.
  Realism: each piece gets a random brightness (`hash(cell)`) and a slight **tilt of its normal**, because hand-made glazed tiles
  are never perfectly flat or even. That breaks up reflections the way real zellige does. Glaze = smooth (roughness 0.12), grout = matte.
- **Kilim rug**: bands of diamonds (`|x| + |y| < r`) in red, orange, black and cream, plus a woven-thread modulation.

### Shadow mapping — `src/shadow.cpp`, `shaders/shadow.*`
1. **Pass 1**: render the scene's *depth only* from the sun (orthographic projection, since sun rays are parallel) into
   a 2048² depth texture: the **shadow map**.
2. **Pass 2**: each pixel is projected into the sun's view (`LightViewProj · position`). If the stored depth is
   closer to the sun than the pixel, something is in between, so the pixel is in shadow.
- **Shadow acne** (stripes caused by the limited depth precision) is fixed by `glPolygonOffset` in pass 1 and a small
  **normal offset** (the point is pushed ~1.5 shadow-map texels along its normal before the lookup: 2 cm in the courtyard, 7 cm in the oasis).
- **PCF** (percentage-closer filtering): 16 lookups around the point are averaged, which gives **soft edges**. With
  `GL_COMPARE_REF_TO_TEXTURE` + `GL_LINEAR`, each lookup is already a hardware-filtered 2×2 comparison (`sampler2DShadow`).
- **Caching**: the scene doesn't move, so the shadow map is only redrawn when the sun moves.

### Time of day
In phase 3 the sun was set with elevation + azimuth sliders and a made-up colour. Since phase 4 its height and colour come
from the sky photo (see "Taking the sun out of the photo"); the *sun azimuth* slider turns the whole sky.

### Lanterns: emissive + point lights
The lantern model's `_glass` and `_lamp` materials get an **emissive** colour (light the surface gives off itself,
added after lighting). Each lantern also has a **point light** (inverse-square falloff, phase 2) that lights the wooden
ceiling and the walls around it. One slider (`lanterns`) scales both.

### Cut-out leaves (alpha test)
The plant leaves are flat quads with a leaf picture with alpha. Pixels with alpha < 0.5 are thrown away with `discard`,
in the normal pass *and* in the shadow pass (otherwise their shadows would be rectangles).

### Performance work (measured, not guessed)
First version: ~32 ms per frame (30 FPS). Each fix was measured by switching one feature off at a time:
| Problem found | Fix | Effect |
|---|---|---|
| `discard` in the shader disables Apple GPUs' hidden-surface removal for *every* object | two shader variants (`#define ALPHA_TEST`), only leaves use the discard one | scene 14.6 → 10 ms |
| shadow map redrawn every frame at 4096² | 2048² + redrawn only when the sun moves | 5.8 → 0 ms |
| 439 draw calls (CPU/driver cost) | **static batching**: merge static objects by material, vertices pre-transformed | 439 → 18 draw calls, CPU 6 → 2 ms |
| 4× MSAA at Retina resolution | removed; **FXAA** post-process anti-aliasing instead | −5 ms |
| 16-bit RGBA HDR buffer | `GL_R11F_G11F_B10F` (HDR in 32 bits) | half the memory bandwidth |

Result: ~100 FPS on the M3 (the screen is 120 Hz). Lesson: **measure first**. The PCF shadows and the 4 lanterns, which we expected to be
expensive, cost almost nothing. MSAA and `discard` were the real problems.

### FXAA — `shaders/fxaa.frag` (was in `post.frag` until phase 7)
Fast Approximate Anti-Aliasing: after tone mapping, look at the brightness of the 4 diagonal neighbours. If the contrast is high,
there's an edge: estimate its direction and blur a little **along** the edge (never across it). It costs a few texture reads per pixel, about 10×
cheaper than MSAA here. Toggle it in the panel and look at the arch edges.

### Bug note: the black window (fixed)
When MSAA was removed, `HdrTarget::resolve()` went with it, and that function was the one that ended with `glBindFramebuffer(GL_FRAMEBUFFER, 0)`.
After that, the post pass and ImGui drew into the HDR FBO again, so the window (framebuffer 0) never got the final image.
`--shot` did not catch it, because `glReadPixels` reads whichever framebuffer is bound, and that was the HDR one.
Fix: bind framebuffer 0 explicitly before the post pass in main.cpp.
Lesson: every pass binds its own target and never assumes the previous pass left the right one bound.

---

## Phase 4 — The Sahara oasis + image-based lighting

### Two worlds, one coordinate system — `src/main.cpp`, `src/scene.cpp`
The oasis is built around `OASIS = (0, 0, -3000)`: 3 km from the courtyard, beyond the camera's far plane (500 m), so the two
worlds can never see each other. Each `World` has its own objects, its own **shadow map** (courtyard: 24 m square;
oasis: 90 m square), and its own atmosphere (fog and haze only in the desert). Only the world the camera is in is drawn.
For now **T** jumps between them; in phase 5 the portal will do it.

### Image-based lighting (IBL) — `src/ibl.cpp`, `shaders/{equirect,irradiance,prefilter,brdf}.frag`
The light no longer comes from "one sun + a flat ambient colour". It comes from a **real 360° HDR photo of a sky**
(Poly Haven `quarry_01`, a sandy plain at sunset). Every direction of the photo is a light source. Done once at load time
(about 0.3 s on the GPU), by rendering into textures:
1. **Photo → cubemap.** The photo is *equirectangular* (longitude → x, latitude → y). We render the 6 faces of a cube
   (a 90° camera looking at each face) and convert each direction to (longitude, latitude) to read the photo.
   Result: 1024² per face, with mipmaps.
2. **Irradiance map (diffuse).** A matte surface facing N gets light from the whole hemisphere around N, weighted by
   cos θ (Lambert, TP 9). `irradiance.frag` adds up the sky over that hemisphere for each N (a Riemann sum).
   The result is very smooth, so 32² per face is enough.
3. **Prefiltered map (specular).** A mirror reflects one direction; a rough surface reflects a cone. For 6 roughness levels
   (0, 0.2 … 1) we average the sky over the GGX lobe, stored in the cubemap's 6 mip levels. Sample directions are chosen
   where the lobe is strong (**importance sampling**, using the Hammersley sequence). Each sample reads a blurrier mip
   when it stands for a larger solid angle (**filtered importance sampling**), which removes "fireflies".
4. **BRDF table.** The full specular integral is split in two (the **split-sum approximation**, Unreal Engine 4):
   *prefiltered sky* × *integral of the BRDF alone*. The second part depends only on (N·V, roughness), so it is a 2D table:
   Fresnel ≈ F0 · scale + bias, with (scale, bias) stored in red and green.

In `pbr.frag`, the ambient term is now:
`diffuse = kD · albedo · irradiance(N)` and `specular = prefiltered(R, roughness) · (F · scale + bias)`,
with R = reflect(−V, N), the mirror direction. This makes the water, brass and glazed tiles reflect a real sky.
The *image-based lighting* checkbox switches back to the phase 3 hemisphere light, for comparison.

### Taking the sun out of the photo — `loadEnvironment()`
The sun is a few pixels thousands of times brighter than the rest (here 74 674 vs about 1). Left in the photo, it would make
noise in the blurred maps and cast **no shadow**. So each pixel brighter than 40 gives its extra energy to an analytic sun:
- **irradiance** E = Σ (extra radiance × pixel solid angle). A pixel's solid angle is (2π/w)(π/h)·cos(latitude);
  pixels near the poles are smaller.
- **direction** = the energy-weighted average direction of those pixels.

The pixel is then clamped. Result: sun elevation 10.1°, colour (5.7, 3.9, 1.6), warm. The total energy is unchanged, but
that part now goes through shadow mapping. The sky shader draws the sun back as a 0.53° disc.

### Sky background — `shaders/sky.*`
The skybox is a cube drawn around the camera using **only the camera's rotation**, so the sky stays infinitely far away.
`gl_Position = (…).xyww` gives depth 1.0, the farthest possible. It is drawn **last**, with `GL_LEQUAL`, so it only fills
pixels nothing else covered.

### Sky visibility in the courtyard (our own addition) — `skyVisibility()` in `pbr.frag`
IBL assumes every point sees the whole sky, which is wrong inside a house: the galleries would glow. In the courtyard the sky
is only visible through the square opening of the roof (|x|,|z| < 3.8 m at y = 7.6 m). Under a gallery, it is visible only
through the arcade *and then* the opening.
- The visible patch of sky is a **rectangle**. From under a gallery, the arcade hole is projected up onto the roof plane
  (central projection from the point) and intersected with the opening.
- **Lambert's formula** gives the exact cosine-weighted solid angle of a polygon (its *form factor*):
  F = (1/2π) Σ over the edges of (angle subtended by the edge) × (N · edge-plane normal).
  Dividing by the form factor of a full sky gives the fraction of sky light that still arrives.
- The hidden part is replaced by **bounce light**: sky and sun reflected by the white lime walls. It is weaker deep under
  the galleries.
- Mirror reflections use one exact ray: does `reflect(−V, N)` leave through the opening? If not, the surface reflects the walls.

### Procedural dunes — `duneHeight()` in `scene.cpp`
A 640 m heightmap (320² grid, so 2 m between vertices) built with `makeParametric`.
- **Value noise**: a random value at each integer point, smoothly interpolated. **fBm** adds octaves: each one has
  2× the frequency and ½ the amplitude, giving big shapes plus details.
- **Dune profile**: wind builds *transverse* dunes. Each one has a long gentle slope on the windward side, a crest, and a
  short steep **slip face** behind it, where sand avalanches at about 32°. We take `t = fract(z / 70 m)` and use a
  smoothstep rise from 0 to 0.72, then a straight drop. Every dune row gets its own height.
- **Domain warping**: z is shifted by noise first, so the crests meander instead of being straight lines.
- The centre is flattened into the oasis floor, with a hollow for the pool.
- **Wind ripples** (pattern 4): only the *normal* is changed, by a sine wave about 12 cm long. It fades out with `fwidth`
  when a ripple gets smaller than a pixel, which avoids shimmering. The low sun makes them stand out.

### Date palms, modelled in code
- **Trunk**: a tube around a curved axis (`makeParametric`). Its radius has rings every 18 cm (old leaf bases) and a
  flared base. The bark texture is tinted brown.
- **Crown**: 22 fronds. Each new frond turns by the **golden angle** (137.5°), as in real palms (*phyllotaxis*), so leaves
  never line up. Young fronds point up, old ones droop. A frond is a ribbon bent by gravity and folded in a V.
- **Leaflets**: cut out in the shader (pattern 3, `frond()`), as slanted stripes of random lengths. The same test runs in
  `shadow.frag`, so the shadows have holes too. Leaves are thin, so the side facing the camera is lit, and sunlight from
  behind shines **through** them (a translucency term).
- **Dates**: bunches of strands carrying small ellipsoids in Deglet Nour amber. The **basket** (Poly Haven) is filled with
  160 of them and stays *dynamic* (not batched): the player will carry it in phase 6.
- About 7300 objects are batched into 8 draw calls.

### Aerial perspective (fog) — end of `pbr.frag`
Far away, the air between the eye and the object adds its own colour. `color = mix(color, airColor, 1 − e^(−density·distance))`
(Beer–Lambert). `airColor` is the **blurred sky in the same direction**, plus a glow towards the sun, so distant dunes fade
into exactly the horizon colour and the edge of the terrain disappears.

### Heat haze — `heatHaze()` in `post.frag`
Air above hot sand bends light, so the far landscape wobbles. In the post pass we read the image slightly to the side, with
a wavy pattern that drifts upward over time. The **depth buffer**, converted back to metres
(2nf / (f + n − z(f − n))), makes it stronger for distant pixels. Only active in the oasis. It is visible only in motion.

### Bugs met in this phase (for the demo)
- **Black irradiance map.** Creating a texture leaves it bound, so the irradiance pass was *reading the texture it was
  writing* (a feedback loop, which is undefined behaviour). Fix: re-bind the sky cubemap before each pass.
  Lesson: never sample a texture that is the current render target.
- **Inside-out normals.** Our parametric meshes have triangles wound opposite to their normals. That never mattered,
  because face culling is off. A `gl_FrontFacing` test added for two-sided leaves therefore flipped the normals of every
  trunk, dune and column, and the sun lit them from behind. Fix: decide the side with `dot(N, viewPos − pos)`, and only
  for cut-out leaves.

### Performance
Loading takes about 3.4 s (the sky maps take 0.3 s). The frame takes about 12–14 ms in either world (70–80 FPS on the
M3 at 2560×1440).

---

## Phase 5 — The portals

### The idea in one sentence
Each portal is a **window onto the other world**. We render the other world from a **virtual camera** into a texture,
then draw the doorway with that texture. Walking through the doorway **moves the camera** to the other world.

### The doorways — `doorFrame()` in `scene.cpp`, `DoorShape` in `mesh.h`
Both portals have the same shape: straight jambs up to J = 1.9 m, then a horseshoe arch (radius 0.85 m, its circle passing
through the tops of the jambs). The frame is 2 boxes (jambs) plus `makeArchPanel` from phase 3.
- **Courtyard**: cut through the north wall (left free in phase 3), centred on x = 1. That's the middle of an arch bay, so
  no column hides it, and it is straight ahead of the starting point.
- **Oasis**: a free-standing gate of rammed earth (*toub*) on the sand, 26 m from the pool, facing it.

**Portal space**: each portal has a matrix `portalM` (portal space → world). In portal space the doorway lies in the z = 0
plane, its bottom-centre at the origin, its front towards +Z.

### The jump matrix — `portalJump()` in `main.cpp`
`X = M_other · R_y(180°) · M_this⁻¹`
1. `M_this⁻¹`: express a point relative to this doorway.
2. `R_y(180°)`: turn around. We walk *into* the front of one doorway and *out of* the front of the other.
3. `M_other`: put it back in the world, at the other doorway.

The same X is used twice:
- **Travelling** (`travel()`): `pos' = X · pos`, and the looking direction `front' = X · front` (rotation part).
- **Virtual camera**: it is our camera moved by X. Its world matrix is X · C, so its view matrix is `view · X⁻¹`.
  Because it uses the **same projection** as our camera, a pixel of the doorway on screen shows exactly what lies behind
  it in the other world. The portal shader just reads `texture(otherWorld, gl_FragCoord.xy / screenSize)`: screen-space
  coordinates, not uvs. That's why it looks like a window and not like a picture on a wall.

### Oblique near plane — `obliqueProjection()` (E. Lengyel)
The virtual camera stands *behind* the other doorway: behind the gate in the oasis, or inside the wall in the courtyard.
Without care, whatever is between it and the doorway (the back of the gate, the wall) would hide the view.
- Normal fix: a clip plane. Instead, Lengyel's trick **replaces the near plane of the projection matrix** with the plane of
  the doorway. Only the third row of the matrix changes (`row3 = plane·k − row4`), and the GPU clips everything behind
  the doorway for free.
- The far plane gets tilted too. It is chosen so that the view volume still contains everything.
- When the camera is closer than 5 cm to the doorway, the normal near plane already does the job, and the oblique matrix
  would become unstable. So we keep the plain one there.

### Walking through without a glitch
- **Crossing test**: each frame, the old and new camera positions are expressed in portal space. If z goes from ≥ 0 to < 0,
  and the crossing point is inside the doorway outline (`insideDoor`: jamb rectangle ∪ arch circle), we travel.
  Crossing beside the doorway (into the wall) does nothing.
- **The near-plane problem**: just before crossing, the doorway is closer than the near plane (5 cm), so it gets clipped,
  and for a frame you would see the inside of the wall. The fix: the portal surface is not a flat shape but a **solid
  28 cm deep** (`makePortalSurface`: the outline extruded backwards). Its back and sides keep covering the screen, and
  since the texture is read in screen space, every face shows the same correct image. Tested 3 cm from the doorway: the
  whole screen is the oasis.
- **One-sided**: a portal is only drawn, and only crossed, from its front. From behind, the gate in the oasis is just an
  empty arch.

### Opening on approach + the shimmer — `shaders/portal.frag`
- `portalOpen` goes smoothly to 1 when the player is less than 6 m in front of the doorway, and back to 0 otherwise.
- Closed: the doorway is filled with a **golden heat-shimmer** (two layers of value noise drifting upwards), a nod to the
  desert behind it. While it is closed, the other world is **not rendered at all**, which saves performance.
- Opening: a disc of the other world grows from the middle, with a wavy noisy edge.
- **Rim**: an HDR glow along the outline. Its distance to the outline comes from a **signed distance function** of the
  shape (`doorway()`: union = min of a box SDF and a circle SDF). The glow is exp(−30·|d|). The values are > 1, ready for
  phase 7's bloom.
- Walking through always works, even if the doorway isn't fully open (someone running at it shouldn't hit a wall).

### Rendering order, per frame — `main.cpp`
1. Shadow maps of **both** worlds (cached; redrawn only when the sun moves). The world seen through the portal needs its
   shadows too.
2. If our portal is open and we are in front of it: render the **other** world from the virtual camera into `portalView`.
   A **scissor rectangle** limits it to the doorway's bounding box on screen, computed by projecting the 8 corners of the
   doorway's box.
3. Render **our** world into the HDR target, then the portal surface reading `portalView`.
4. Post-processing (tone mapping, gamma, FXAA) on the result. Both worlds go through the same tone mapping, so the colours
   match across the doorway.

`drawWorld(world, view, proj, eye)` is the one function used for both views. That's why the world through the portal is
lit exactly like the real one: same sky, same sun, its own shadows and fog.

### No recursion needed
Looking through a doorway, the other doorway is always *behind* the virtual camera (we look out of it), so a portal never
sees a portal. Only one extra view per frame.

### Performance
About 68 FPS in the courtyard with the doorway closed. About 60 FPS with it open: the scissor keeps the second world
small on screen, except when you stand in the doorway.

## Phase 6 — Gameplay: walking, the basket, maghrib

### The whole loop
Courtyard: *"The guests are coming… and there are no dates in the house."* → walk to the doorway → oasis → **E** takes
the basket by the palm → walk back through → **E** near the meida puts it down → the lanterns light up, the sun goes
down to dusk (maghrib), and the teapot steams. A line of text at the top of the screen tells the story, and a hint
(`E - take the dates`) appears when an action is possible.

### Walking instead of flying — `move()` and `collide()` in `main.cpp`
- WASD moves on the **horizontal plane** (the look direction with y removed), at 2 m/s, 4.5 m/s with SHIFT.
  **F** switches back to the old free-fly camera (handy for the demo).
- **Height**: eyes 1.65 m above the ground. The ground is 0 in the courtyard and `duneHeight(x, z)` in the oasis, the same
  function that built the terrain mesh, so the feet always touch the sand.
- **Head bob**: a small sine on the height, driven by the distance walked (not by time), so it stops when you stop.
- **Collisions in 2D**: the player is a circle (r = 0.25 m) seen from above. Obstacles are circles (columns, fountain,
  palms, vases) or boxes (walls, door jambs); the meida is a circle. For each obstacle, find the closest point on it; if it is closer
  than r, push the player out along that direction. Two passes handle corners where two walls push at once.
  Sliding along walls comes for free, because only the part of the move that goes into the wall is removed.
- Each collider is added **where the object is built** (`scene.cpp`), so the geometry and its collider can't drift apart.
- Oasis: you can't walk farther than 290 m from the centre (the terrain is 640 m wide).

### The basket — an object that travels between worlds
- The basket's parts (woven body + batched dates) live in `scene.basket` with their own matrix `basket.M`, plus
  `basket.world` (0 = courtyard, 1 = oasis) and `basket.carried`.
- **Taking it**: closer than 2.2 m **and** looked at (`dot(dirToBasket, front) > 0.75`, a cone of about 40°).
- **Carrying it**: every frame `basket.M` is rebuilt from the camera: 0.5 m ahead, 0.22 m right, 0.45 m below the eyes,
  facing where we walk, with a small sway in step with the head bob.
- **Through the portal**: when we teleport, a carried basket simply changes `world`. It is drawn in whichever world it
  belongs to, so it also shows up correctly *through* the doorway.
- **Putting it down**: near the meida it goes to the exact spot on the rug and starts the event. Anywhere else it is put
  0.9 m ahead on the ground (dune height in the oasis).
- **Shadow cache**: the shadow maps are only redrawn when the sun moves (phase 3). Moving the basket would leave a stale
  shadow, so taking or dropping it invalidates that world's cache (`shadow.lastSun = vec3(0)`).
  A carried basket is not drawn into the shadow map: it would cast a big shadow over our own view.

### Maghrib — the event (`eventT`, `dusk`, `lanternLevel`)
`eventT` counts the seconds since the dates arrived. Everything is a `smoothstep` of it, so all of it fades smoothly:
- **Lanterns**: `lanternLevel = smoothstep(1, 5, t)`. Their point lights and their emissive glass fade in. At the start
  they are off (level 0).
- **Dusk**: `dusk = smoothstep(0, 8, t)`. The sun drops to 20 % (×(1 − 0.8·dusk)), and the sky and IBL ambient are
  multiplied by `skyScale = 1 − 0.65·dusk` in `pbr.frag` and `sky.frag`. The warm lanterns now matter more than the sky:
  the mood shifts from sunset to evening.
- **Eye adaptation (simple)**: exposure × (1 + 0.6·dusk), the way our eyes adjust when it gets darker. Without it the
  final scene was just grey.

### Steam particles — `src/particles.*`, `shaders/steam.*`
- **CPU simulation**: about 25 particles per second come out of the teapot spout, each with a position, a velocity, an age
  and a lifetime (2.5–3.5 s). Every frame: buoyancy (hot air rises) with drag, and a small swirl from a sine of time plus each
  particle's random seed, so the plume curls. Dead particles are removed from the list (at most about 90 are alive at once).
- **Instancing**: one draw call for all particles. Each particle is a per-instance attribute (`glVertexAttribDivisor(…, 1)`):
  position, size, alpha. The 4 corners of the quad come from `gl_VertexID` (triangle strip), so there is no vertex buffer
  for the quad.
- **Billboards**: the corners are offset along the camera's right and up axes (taken from the view matrix), so each quad
  always faces the camera.
- **Looks**: a gaussian puff `exp(−3.5r²)`, growing with age (2 → 14 cm), alpha `0.35·sin(π·√t)` (quick fade in, slow
  fade out). Lit by the sky plus the lanterns, so it turns warm when they come on.
- **Transparency**: **premultiplied alpha** (`glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`), depth test on but **depth
  writes off** (a puff must not hide the puff behind it), and particles sorted **back to front** by distance to the camera.
  They are drawn after the opaque world and the sky.

### Test hooks
Interaction needs key presses, which a screenshot can't make. So shot mode has env switches (top of this file):
`GROUND`, `WALK`, `CARRY`, `STORY`. Checks done: the fountain stops the walk at its rim; in the oasis the camera follows
the dunes and stops against a palm trunk; carrying the basket through the portal; the dusk scene with steam.

### Performance
63 FPS in a real window (about 16 ms/frame), the same as phase 5: the gameplay is cheap, and the particles are one draw
call.

## Phase 7 — Polish: SSAO, bloom, god rays, blowing sand

### The frame now (`main.cpp`, steps 1–7)
```
shadow maps ─▶ portal view ─▶ scene (pbr.frag) ─┬─ colour (HDR)  ─┬─ bloom: 6 mips down, 5 up
                                               ├─ ambient (HDR)  │
                                               └─ depth ──────────┼─ SSAO (½ res) ─ blur
                                                                  └─ god rays (¼ res)
     post.frag: colour − ambient·(1−AO) + bloom + rays → exposure → ACES → gamma ─▶ 8-bit image ─▶ fxaa.frag ─▶ screen
```
Each effect has a checkbox and sliders in the Debug panel, and **show** displays one buffer alone. That's the best way to
explain each one at the demo.

### SSAO — `shaders/ssao.frag`, `ssao_blur.frag`
- **Idea**: IBL lights every point as if it saw the whole sky. A corner, the foot of a column or the gap under the meida
  sees less of it. SSAO estimates this from the **depth buffer alone** (screen space).
- **Per pixel**:
  1. Rebuild the 3D position from the depth (inverse projection).
  2. Rebuild the normal from the neighbours' depths. On each axis take the closer neighbour, so the normal isn't tilted
     at silhouettes.
  3. Place 16 test points in a half-sphere of 0.8 m above the surface. The kernel is random but denser near the centre,
     and is rotated per pixel by a 4×4 repeating angle.
  4. Project each point: if the depth buffer there is **in front of** the point, the point is inside something, so that
     direction is blocked.
  5. **Range check**: a surface much farther than the radius doesn't count (a column 5 m in front isn't touching the
     wall behind it).
- **Half resolution + 4×4 blur**. The 4×4 blur removes exactly the 4×4 rotation pattern. It is *bilateral*: neighbours at
  a different depth are ignored, so the occlusion doesn't bleed across edges. The SSAO pass stores (occlusion, depth)
  together (RG16F), so the blur reads one texture.
- **Only the ambient light**: direct sun and lanterns already have shadows. So the scene pass writes its ambient part
  into a **2nd render target** (MRT: `layout(location = 1) out AmbientOut`, `glDrawBuffers(2, …)`), and post.frag
  subtracts `ambient × (1 − AO)`. The sky, portal and steam shaders write 0 there.

### Bloom — `shaders/bloom_down.frag`, `bloom_up.frag` (Jimenez, Call of Duty: Advanced Warfare 2014)
- Real lenses (and eyes) scatter a little of every light around it. It is only noticeable around very bright things:
  the lanterns, the portal rim, the sun. That's why we needed HDR: a lantern at 12 must glow more than a white wall at 0.9.
- **Down**: 6 mips, each half the size of the previous one, with a 13-tap filter (5 overlapping 2×2 boxes). It is smooth,
  so the glow doesn't flicker when the camera moves.
- **Karis average** on the first step: each box is weighted by 1/(1 + brightness). Without it, the sun disc (radiance
  about 60 000) or one shiny pixel makes a big flickering blob ("firefly").
- **Up**: from the smallest mip, a 3×3 tent blur **added** (`glBlendFunc(GL_ONE, GL_ONE)`) onto the next bigger one.
  Small mips give a wide glow, big mips a tight one; summed, they give the long soft tail of a real glow.
- **Mix**: `mix(scene, bloom, 0.04)`. No threshold: every pixel gives 4 % of its light to its neighbourhood, so energy is
  conserved, and only bright things show it.

### God rays — `shaders/godrays.frag` (K. Mitchell, GPU Gems 3 ch. 13)
- **Source**: pixels where the depth buffer shows **sky** (depth = 1), brighter near the sun on screen.
- **Radial blur**: from each pixel, 48 steps towards the sun's screen position (the direction `sunDir` projected with
  w = 0, as a point at infinity). Add up the source, each step weighted a bit less (decay 0.965).
  Where fronds, a wall or an arch hide the sky, that line carries nothing: dark shafts between bright ones.
- Faded out when the sun is behind us (`dot(front, sunDir)`), coloured by `sunColor` (so it dims at dusk too).
- **Quarter resolution** with a per-pixel random start (interleaved gradient noise) to hide the banding: rays are blurry
  by nature.
- **Limit (for the demo)**: it's a screen-space trick. When the sun is behind a dune it still glows, because it only
  knows what's on screen.

### Blowing sand — `Sand` in `src/particles.*`
- 500 dust puffs in a 60 m square around whoever looks at the oasis: us, or the virtual camera through the doorway.
  Puffs that leave the square or get old are replaced, so the 640 m desert never needs simulating.
- They move with the wind (2.2, 0.9) m/s in gusts, and **follow the dunes**: y = `duneHeight(x, z)` + their own height
  (0.3–1.5 m).
- They use the same instanced billboards as the steam (`Billboards` is now shared), **stretched 3 : 0.6** into low,
  wide streaks. Each one stays higher than its half-height, so it never cuts into the sand (no soft particles needed).

### Performance
Measured at 2560×1440 (Retina), vsync off:

| view | no effects | all effects |
|------|------------|-------------|
| courtyard, start | 15.4 ms | 18.3 ms |
| oasis, facing the sun | 12.8 ms | 16.5 ms |

### Bugs met in this phase
- **Depth prepass made things slower** (+6 ms). The first SSAO version drew the scene twice: depth first, then shading.
  On Apple GPUs (tile-based with hidden-surface removal) that's pure overhead: the GPU already shades each pixel once,
  and the prepass forces the depth buffer out to memory mid-frame. Fixed by computing SSAO **after** the scene pass and
  removing the occluded ambient in post (the MRT trick above).
- **FXAA × composite**: FXAA reads its input 9 times. When that input was "scene + AO + bloom + rays + tone map", all of
  it ran 9 times per pixel. Fixed by splitting: composite once into an 8-bit texture, then FXAA reads only that (−1.3 ms).
- **God rays too strong**: a wide glow made the palms look ghostly. Tightened the source around the sun and cut the
  strength to 0.15.
- **Leaf cut-out mismatch**: shadow.frag used a simpler frond shape than pbr.frag (no random leaflet length), so the shadows
  of the leaflet tips didn't match the leaves. Now the same formula is used in both.

### Not done
Ambient sound and an NPC: they need assets (CC0 audio, a rigged and animated character) that we can't download as
easily as the Poly Haven textures. Left as ideas.
