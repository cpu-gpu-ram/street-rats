"""Narration scripts for the devlog videos. Shots name B-roll segments ("SHOT name secs" in the log)
with an offset in seconds. Code cards show real code from the game, trimmed to fit (// ... marks a cut)."""
import os

HOME = os.path.expanduser("~")
FOOT = os.path.join(HOME, "Projects/game-hub/demo/footage")

STREET = {
    "title": "STREET RATS  //  devlog",
    "footage": os.path.join(FOOT, "street-broll.mp4"),
    "log": os.path.join(FOOT, "street-broll.log"),
    "out": "street-rats-devlog.mp4",
    "sections": [
        {"shots": [("traffic", 3)], "lines": [
            "This is Street Rats.",
            "Fifteen cars, five tracks, cops, and oncoming traffic, in a download of about four megabytes.",
            "Let me show you what's going on under the hood.",
        ]},
        {"fixed": 3.8, "shots": [("title", 0.2)]},
        {"label": "01  THE IDEA", "shots": [("start", 0), ("start", 9)], "lines": [
            "The idea is simple. Late night street racing, but small and a little toy like.",
            "You line up against five rivals, drift through the corners, thread through traffic, and try not to get caught.",
        ]},
        {"label": "02  THE LOOK", "shots": [("cars", 0)], "cards": [{
            "file": "meshgen.cpp  —  the Kitsune",
            "hl": [2, 3, 7, 8],
            "code": """case M_KITSUNE: {  // low rotary car
  b.wheels(0.30f, 0.26f, 0.65f, 0.92f, ...);
  b.body(-1.44f, 1.48f, 0.34f, 0.33f, 0.25f,
         {{1.48f, 0.46f}, {1.40f, 0.56f}, ...});
  b.cab({...});
  b.sym([&](float s) {
    // pop-up headlights, raised
    P.box({s * 0.50f, 0.80f, 1.12f}, ...);
    D.cylinder({s * 0.50f, 0.62f, -1.445f}, ...);
  });
  b.exhaust(0.40f, 0.30f, -1.45f, 0.05f);
  b.exhaust(0.52f, 0.30f, -1.45f, 0.05f);
  b.pc.paintCol = {222, 36, 44, 255};
  break;
}""",
            "note": "every car is built from boxes and cylinders at startup",
        }], "lines": [
            "People ask why it looks so simple. Low poly is the point.",
            "The trucks, the track pieces and some decorations come from Kenney's free racing kit. Credit to Kenney.",
            "Every other car is built in code when the game starts. A side outline, a cabin, then boxes and cylinders for the lights and exhausts.",
            "No modelling program. That's a big part of why the download is so small.",
        ]},
        {"label": "03  THE CARS", "shots": [("cars", 8), ("snow", 0)], "cards": [{
            "file": "car.cpp  —  one line per car",
            "hl": [2, 4],
            "code": """// name, accel, top speed, grip, drift grip, ...
{"KITSUNE", ..., 16.5f, 31.5f, 10.f, 2.0f, ... RWD},
{"HACHI",   ..., 14.5f, 29.f,   9.f, 1.7f, ... RWD},
{"KAZE R",  ..., 17.5f, 32.5f, 11.f, 2.6f, ... AWD},
{"RONIN",   ..., 18.5f, 31.f,  11.5f, 2.5f, ... AWD},

// traction: four-wheel drive puts its power
// down on any surface
float traction = spec.drive == AWD
    ? 1.f
    : lerpf(1.f, surface, 0.6f);""",
        }], "lines": [
            "Each car is one line of numbers. Acceleration, top speed, grip, drift grip, and which wheels are driven.",
            "The Hachi has no power, but its rear end slides forever.",
            "Four wheel drive puts its power down on any surface, so on snow the Ronin rally car is king.",
        ]},
        {"label": "04  THE RIVALS", "shots": [("touge", 0), ("start", 8)], "cards": [{
            "file": "car.cpp  —  how fast can the AI go?",
            "hl": [2, 6, 7],
            "code": """// the fastest speed from which every bend
// in braking range can still be made
for (float d = 2; d <= 72; d += 2.5f) {
  float kk = tr.lineCurvAt(c.s + d);
  if (kk < 0.004f) continue;
  float vk = cornerSpeed(c.spec, kk, ...);
  vT = std::min(vT,
      sqrtf(vk * vk + 2 * planBrake * (d - 3)));
}""",
        }], "lines": [
            "The rivals drive with the same physics you do. No cheating on grip.",
            "Every frame they look about seventy metres down the road, find the tightest bend, and work out the fastest speed that still lets them brake in time.",
            "There's a skill slider from one to ten. Low skill drivers brake too late and make mistakes. High skill ones defend the inside line.",
        ]},
        {"label": "05  TRAFFIC", "shots": [("traffic", 0)], "cards": [{
            "file": "game.cpp  —  near misses",
            "hl": [5, 6, 7],
            "code": """// near misses: pass close at speed without
// touching; oncoming traffic pays double
if (d < 3.4f && rel > 9 && ...) nearCand[id] = 1;
if (nearCand[id] && d > 5.f) {
  bool oncoming = o.role == R_TRAFFIC
                  && o.dir < 0;
  int pts = o.role == R_COP || oncoming
            ? 600 : 300;
  score += pts;
}""",
        }], "lines": [
            "Traffic runs both ways. Passing close at speed without touching is a near miss.",
            "Oncoming cars and cops pay double. The game rewards you for taking the stupid line.",
        ]},
        {"label": "06  DRIFT", "shots": [("touge", 8)], "cards": [{
            "file": "game.cpp  —  drift scoring",
            "hl": [3, 4],
            "code": """// points grow with angle and speed;
// the multiplier with how long you hold it
if (pl.drifting && spd > 8) {
  driftT += dt;
  driftMult = 1 + std::min(4, (int)(driftT / 1.5f));
  driftPts += fabsf(pl.slip) * RAD2DEG * spd
              * dt * 0.5f * driftMult;
}
if (pl.impact > 2.5f && driftPts > 0)
  popup("DRIFT LOST", C_RED, 40, 1.2f);""",
        }], "lines": [
            "Drifting scores by angle times speed, and the multiplier climbs every second and a half you hold it, up to five times.",
            "Hit something mid drift and it's gone. Drift lost.",
        ]},
        {"label": "07  COPS", "shots": [("cops", 0), ("cops", 10)], "lines": [
            "Drive like that for long enough and the cops show up.",
            "Heat builds the longer you misbehave, and more cars join the chase. They don't race you. They try to ram you.",
        ]},
        {"label": "08  SOUND", "shots": [("hyper", 0), ("dusk", 0)], "cards": [{
            "file": "audio.cpp  —  a simulated gearbox",
            "hl": [1, 2, 3, 4, 9],
            "code": """int gear = S.gear;
while (gear < E.gears
       && spd > gearTop(gear) * top * 0.97f) gear++;
while (gear > 1
       && spd < gearTop(gear - 1) * top * 0.80f) gear--;
float r = spd / (gearTop(gear) * top);
// wheelspin flares the revs
if (pl.drifting) r += fabsf(pl.slip) * 0.3f;
if (gear != S.gear) {
  if (E.turbo && up) PlaySound(S.blowoff);
  if (E.pops) S.popsLeft = 1;
}""",
        }], "lines": [
            "The engine sound runs on a little simulated gearbox. Speed picks the gear, the gear sets the revs, and the revs set the pitch.",
            "Turbo cars blow off on the upshift, some engines crackle when you lift, and the electric car just whines.",
        ]},
        {"label": "09  RUNNING ON PHONES", "shots": [("snow", 4), ("hood", 0), ("far", 0)], "cards": [{
            "file": "render.cpp  —  less work, same look",
            "hl": [2, 7, 12],
            "code": """// shader: skip lamps that are too far away
if (d2 > 576.0) continue;  // 24 units

// phones: draw the world at about 720 lines,
// then scale up. HUD stays full resolution.
bool Renderer::useWorldTarget(int sw, int sh) {
  const int H = 720;

// skip anything outside the camera's view
auto inView = [&](Vector2 p, float radius) {
  float z = dot(p - eye, fwd);
  return x <= z * halfTan + radius * 1.6f;
};""",
        }], "lines": [
            "The first phone build was way too slow.",
            "So the lighting skips lamps that are too far away, phones draw the world at about seven hundred and twenty lines and scale it up, and anything behind the camera isn't drawn at all.",
            "Same look, a lot less work.",
        ]},
        {"label": "", "shots": [("end", 0)], "game_vol": 0.5, "lines": [
            "Street Rats is free, on Linux and Android, with controller support. The link is in the description.",
            "So, which car are you taking up the mountain pass?",
        ]},
    ],
}

GAMES = {"street": STREET}
