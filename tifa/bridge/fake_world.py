#!/usr/bin/env python3
"""A tiny stand-in for Unity: connects to tifa_bridge and plays a few ticks.

Run tifa_bridge first, then:  python3 bridge/fake_world.py
With  tifa_bridge --web bridge/web-sample.json  she looks the silver box up
before she goes near it, and you can watch what she reads.

Iteration 11: Jo stands by the stove and warns her it is hot; from tick 16
Jo walks to the stove without heeding words, and the sighting carries Jo's
velocity as the eyes' tracker would give it ("v", units a tick). Her body
does what she asks: a word (Jo does not stop), a step in (Jo stops at her),
or moving a thing aside.

Iteration 12: Jo's warning reaches her doubtfully ("conf" 0.5, as her ears
would say of a mumbled word), so she asks back ("Did you say "careful"?")
and Jo answers yes; the warning she calls out unasked comes back marked
"loud". With  tifa_bridge --ears 7779 --voice 7780  and tifa_ears and
tifa_voice running, what the ears hear is added to these words, placed at
Jo, and everything she says is said aloud.

Iteration 13: at tick 26 a noise comes from the far corner (8, 9); Jo is
there and gives no orders, so she watches what Jo does (nothing: no big
deal) and puts it on her list for when she is free. The state at the end
shows the list and the tally.

Iteration 14: Jo's sighting says which way Jo faces ("facing"). Jo calls
her by name at tick 4 ("Tifa, come here") and says "I am your owner" at
tick 6: a dealing first, so she takes it. The noise at 26 reaches her as a
direction only ("bearing", a microphone array), with nothing there to see:
she looks that way, takes it to be a few steps off, and asks Jo first, her
owner; Jo says yes. With  --no-place  the observation says "place": -1 (a
body that cannot tell her which room she is in) and she works it out.

Iteration 15: each sighting carries the eyes' "track" id, as Unity's eyes do
(a second witness to a thing's identity, after where it is), and Jo's
velocity goes with it only once Jo is on the move, as a tracker that waits
for evidence gives it. Jo heading for the stove counts after two of Jo's
steps are seen (the user's rule: a little slower, for fewer false alarms),
so the word comes at tick 18 rather than 17.
"""
import json
import math
import socket
import sys

ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
HOST, PORT = "127.0.0.1", int(ARGS[0]) if ARGS else 7777
NO_PLACE = "--no-place" in sys.argv


def main():
    s = socket.create_connection((HOST, PORT))
    f = s.makefile("rw", encoding="utf-8", newline="\n")

    def send(obj):
        f.write(json.dumps(obj) + "\n")
        f.flush()
        return json.loads(f.readline())

    x, y = 2.0, 5.0
    stove = {"x": 6.0, "y": 5.0}
    ball = {"x": 3.0, "y": 8.0}
    jo = {"x": 7.2, "y": 5.6}  # beside the stove, to warn her about it
    jo_v = (0.0, 0.0)
    heard = []
    contact, pain = False, 0.0
    look = None  # where she last asked to look (iteration 10): that thing is seen whole, the other roughly
    asked_back = False
    sounds = []
    asked_jo = False
    for t in range(34):
        pain *= 0.6
        if t == 26:
            # Something unexpected (iteration 13), heard as a direction only (iteration 14):
            # degrees counterclockwise from +x, toward the far corner (8, 9).
            bearing = math.degrees(math.atan2(9.0 - y, 8.0 - x))
            sounds = [{"placed": False, "bearing": round(bearing, 1), "level": 0.7, "kind": "noise"}]
        if t == 1:
            heard = [{"x": jo["x"], "y": jo["y"], "word": "careful, the stove is hot", "conf": 0.5}]  # mumbled (iteration 12)
        if t == 4:
            heard = [{"x": jo["x"], "y": jo["y"], "word": "Tifa, come here"}]  # her name (iteration 14)
        if t == 6:
            heard = [{"x": jo["x"], "y": jo["y"], "word": "I am your owner"}]  # a standing authority (iteration 14)
        if t == 3:
            jo = {"x": 6.0, "y": 1.0}  # Jo goes off to the side
        if t == 16:
            jo_v = (0.0, 0.35)  # and walks back to the stove, not hearing a thing

        def seen(thing, qualities, track):
            # Eyes with a focus: the thing she looks at (within 0.8) is seen
            # clearly, anything else from the corner of her eye, at 0.4. The
            # eyes' track id comes with it (iteration 15).
            focus = look is None or ((thing["x"] - look["x"]) ** 2 + (thing["y"] - look["y"]) ** 2) ** 0.5 <= 0.8
            conf = 1.0 if focus else 0.4
            return {"x": thing["x"], "y": thing["y"], "qualities": [dict(q, conf=conf) for q in qualities], "track": track}

        # Which way Jo faces (iteration 14): where Jo walks, else at her.
        if jo_v != (0.0, 0.0):
            jo_facing = [jo_v[0], jo_v[1]]
        else:
            jo_facing = [x - jo["x"], y - jo["y"]]
        obs = {
            "t": t, "place": -1 if NO_PLACE else 0, "x": x, "y": y,
            "extent": {"xmin": 0, "xmax": 20, "ymin": 0, "ymax": 10},
            "view": {"x": 1.0, "y": 0.0, "fov": 360},  # which way the eyes face; 360: all round
            "sightings": [
                seen(stove, [{"key": "kind", "tag": "object"}, {"key": "shape", "tag": "box"},
                             {"key": "color", "tag": "silver"}, {"key": "size", "num": 0.6}], 1),
                seen(ball, [{"key": "kind", "tag": "object"}, {"key": "shape", "tag": "round"},
                            {"key": "color", "tag": "red"}, {"key": "size", "num": 0.2}], 2),
                dict(seen(jo, [{"key": "kind", "tag": "person"}, {"key": "face", "tag": "jo"},
                               {"key": "shape", "tag": "upright"}, {"key": "size", "num": 0.9},
                               {"key": "state", "tag": "normal"}], 3), facing=jo_facing,
                     **({"v": list(jo_v)} if jo_v != (0.0, 0.0) else {})),
            ],
            "heard": heard,
            "sounds": sounds,
            # The room as the eyes would read it (iteration 16): its four corners, the doorway in the
            # wall at x = 10, and how far they see each way (all round, nothing in the way: the walls).
            "corners": [{"x": 0, "y": 0}, {"x": 0, "y": 10}, {"x": 10, "y": 0}, {"x": 10, "y": 10}],
            "doorways": [[10, 4, 10, 6]],
            "scan": {"x": 1.0, "y": 0.0, "fov": 360, "depth": [round(min(abs((10 - x) if abs(math.cos(math.radians(a))) < 1e-6 else ((10 - x) / math.cos(math.radians(a)) if math.cos(math.radians(a)) > 0 else (x / -math.cos(math.radians(a))))),
                                                                          abs((10 - y) / math.sin(math.radians(a))) if math.sin(math.radians(a)) > 0 else (abs(y / math.sin(math.radians(a))) if math.sin(math.radians(a)) < 0 else 30.0),
                                                                          30.0), 2) for a in [180 - (i + 0.5) * 2.5 for i in range(144)]]},
            "body": {"battery": 90.0, "docked": False, "pain": round(pain, 3), "contact": contact,
                     "collision": False, "pushed": False, "stop": False},
            "world": "sim",  # a real body says "real"
        }
        contact = False
        heard = []
        sounds = []
        intent = send(obs)
        act = intent["act"]
        for line in intent.get("journal", []):
            print("   " + line)
        look = intent.get("look", look)  # where to look next (iteration 10); no look: the head stays
        looking = f" look=({look['x']:.1f},{look['y']:.1f})" if look else ""
        loud = " LOUD" if intent.get("loud") else ""  # called out (iteration 12): the voice says it louder
        print(f"t={t:2d} pos=({x:.1f},{y:.1f}) -> {act}{loud} target=({intent['tx']:.1f},{intent['ty']:.1f}) stop_at={intent['stop_at']:.1f}{looking}")
        if act == "say" and intent["text"].startswith("Did you say") and not asked_back:
            # She was not sure what Jo said (iteration 12): Jo says yes, clearly.
            asked_back = True
            heard = [{"x": jo["x"], "y": jo["y"], "word": "yes"}]
            print("      (Jo answers: yes)")
        if act == "say" and "Should I go and see?" in intent["text"] and not asked_jo:
            # Asked first, as her owner (iteration 14): Jo says yes.
            asked_jo = True
            heard = [{"x": jo["x"], "y": jo["y"], "word": "yes"}]
            print("      (Jo answers: yes)")
        if act in ("approach", "approach-cautiously", "explore", "go-to-dock"):
            dx, dy = intent["tx"] - x, intent["ty"] - y
            d = (dx * dx + dy * dy) ** 0.5
            step = min(1.0, max(0.0, d - intent["stop_at"]))
            if d > 1e-6:
                x += dx / d * step
                y += dy / d * step
        elif act == "retreat":
            dx, dy = x - intent["tx"], y - intent["ty"]
            d = (dx * dx + dy * dy) ** 0.5 or 1.0
            x += dx / d
            y += dy / d
        elif act == "look-up":
            pass  # the bridge's --web pages answer it; the body stays put
        elif act == "step-in":
            # Her body in the way (iteration 11): straight to the spot, touching no one.
            dx, dy = intent["tx"] - x, intent["ty"] - y
            d = (dx * dx + dy * dy) ** 0.5
            if d > 1e-6:
                x += dx / d * min(1.0, d)
                y += dy / d * min(1.0, d)
            print(f"      (she says: {intent['text']})")
        elif act == "move-aside":
            put = intent.get("put", {})
            print(f"      (she moves the thing at ({intent['tx']:.1f},{intent['ty']:.1f}) to ({put.get('x', 0):.1f},{put.get('y', 0):.1f}))")
        elif act == "say" and intent.get("text"):
            print(f"      (she says: {intent['text']})")
        elif act in ("touch", "touch-carefully"):
            # The stove is hot: a touch makes contact and hurts (less if careful).
            if ((stove["x"] - x) ** 2 + (stove["y"] - y) ** 2) ** 0.5 <= 0.8:
                contact = True
                pain = 0.95 * (0.3 if act == "touch-carefully" else 1.0)
            elif ((ball["x"] - x) ** 2 + (ball["y"] - y) ** 2) ** 0.5 <= 0.8:
                contact = True  # the ball is fine to touch
        # Jo walks on, unless she stands in the way; at the stove, Jo is burned.
        if jo_v != (0.0, 0.0):
            nx, ny = jo["x"] + jo_v[0], jo["y"] + jo_v[1]
            if act == "step-in" and ((nx - x) ** 2 + (ny - y) ** 2) ** 0.5 < 0.7:
                jo_v = (0.0, 0.0)
                print("      (Jo stops: Tifa is in the way)")
            else:
                jo = {"x": nx, "y": ny}
                if ((jo["x"] - stove["x"]) ** 2 + (jo["y"] - stove["y"]) ** 2) ** 0.5 <= 0.8:
                    jo_v = (0.0, 0.0)
                    print("      (Jo is burned by the stove)")
    print(send({"cmd": "say"})["say"])
    print(send({"cmd": "journal", "n": 6})["journal"])
    print(send({"cmd": "state"})["gaze"])  # where she looks and what she has in mind (iteration 10); her ears' tally (iteration 12)
    print(send({"cmd": "worldview"})["worldview"])  # her belief, values and lifestyle (iteration 9)
    s.close()


if __name__ == "__main__":
    main()
