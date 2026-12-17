# The bridge protocol

Tifa's mind runs as a server (`tifa_bridge`). A world connects over TCP
(`127.0.0.1:7777` by default) and the two exchange **one JSON object per line**.
The headless C++ world, a Unity scene and, later, the real robot body all speak
this same format. The mind does not know or care which one is on the other end.

## World → Tifa: an observation, once per tick

```json
{"t": 12, "place": 0, "x": 2.0, "y": 5.0,
 "extent": {"xmin": 0, "xmax": 20, "ymin": 0, "ymax": 10},
 "home_route": 7.4,
 "sightings": [
   {"x": 6.0, "y": 5.0, "qualities": [
      {"key": "kind", "tag": "object", "conf": 1.0},
      {"key": "shape", "tag": "box", "conf": 1.0},
      {"key": "color", "tag": "silver", "conf": 0.9},
      {"key": "size", "num": 0.6, "conf": 1.0},
      {"key": "temperature", "num": 0.95, "conf": 0.9}]}
 ],
 "heard": [{"x": 4.0, "y": 4.0, "word": "no"}, {"x": 4.0, "y": 4.0, "word": "come here", "conf": 0.45}],
 "sounds": [{"x": 8.0, "y": 9.0, "level": 0.7, "kind": "noise"}, {"placed": false, "level": 0.3},
            {"placed": false, "bearing": 35.0, "level": 0.6}],
 "scan": {"x": 1.0, "y": 0.0, "fov": 90.0, "depth": [7.1, 7.0, 6.8, 16.0, 16.0, 6.9, 7.2]},
 "corners": [{"x": 10.0, "y": 0.0, "confidence": 0.8}, {"x": 10.0, "y": 10.0, "confidence": 0.8}],
 "doorways": [[10.0, 4.0, 10.0, 6.0]],
 "walls": [{"x0": 10.0, "y0": 0.0, "x1": 10.0, "y1": 4.0, "end0": "corner", "end1": "opening"},
           {"x0": 10.0, "y0": 6.0, "x1": 10.0, "y1": 10.0, "end0": "opening", "end1": "corner"},
           {"x0": 20.0, "y0": 2.3, "x1": 20.0, "y1": 7.7, "end0": "behind", "end1": "behind"}],
 "body": {"battery": 87.5, "docked": false, "pain": 0.0, "contact": false, "collision": false, "pushed": false, "fell": false, "stop": false},
 "web": true,
 "read": [{"site": "homesafety.example", "about": [{"key": "shape", "tag": "box"}, {"key": "color", "tag": "silver"}],
           "says": "careful", "text": "Silver boxes in a kitchen are often stoves, and stoves can be hot. Do not touch."}],
 "world": "sim"}
```

- `place`: an id for the room or area Tifa is in. The world decides what counts
  as a place; the mind keeps one list of expected things per place.
  Iteration 14: `-1` is a body that cannot tell her which room she is in.
  She works it out from what she sees: a place is known by its stay-put
  things (seen three times or more, staying put 0.6 or more, never a
  person) where they should be and like themselves; another place's things
  explaining what she sees better, she is there ("I know this place: room 2
  (the cool silver box is here)"); none of what should be in view here
  there, and things she does not know, it is a new place ("a place I have
  not been before (none of what I expect to see here is here, and things I
  do not know are): I call it room 3"); unsure, she calls nothing missing.
  Someone saying "this is the kitchen" (21 room names, said in a few ways)
  names the place she is in ("Jo says this is the kitchen: I will call it
  that (it was room 1 to me)"), and "where are we" ("what room is this") is
  answered ("We are in the kitchen." / "In what I call room 1. Nobody has
  told me its name."). Positions are the body's own floor coordinates
  either way.
- `extent`: the walkable area the body's navigation knows about (optional).
- `sightings`: what the perception models report. **Descriptions, not
  conclusions**: a quality is a key with either a `tag` (symbolic) or a `num`
  (0..1), plus a confidence. Never send a sighting id; recognising things is
  the mind's job. People carry `kind: person`, a stable `face` tag from a
  re-identification model, and a `state` tag (`normal`, `frowning`, `sad`,
  `confused`, `agitated`, `hurt`, `danger`, `unconscious`; since iteration 9
  also `alone`, `left out` and `pushed around`, which the activist's focus
  is cued by). Any other tag a thing carries (`detail: buttons`, `finish:
  plain`) can cue a focus of her lifestyle, if her worldview names it.
- `heard`: words from Tifa's fixed vocabulary with where they came from. Hold
  words back while `stop` is asserted. Answers: `yes`, `no`, `not now`. Asks:
  `help`, `stop`. Requests (iteration 4): `come here`, `follow me`, `wait`,
  `go away`, and `thank you`. Requests are small needs of the person's own
  making, honoured when nothing more serious is going on, and never serious
  themselves; `wait` holds Tifa still for a while unless someone is in real
  need; `thank you` is a good moment between them (liking grows), never a
  reward. A spoken `stop` is obeyed, ends any request, and is recorded for
  that person as *asking* (the opposite of forcing). The hardware stop is
  nobody's doing and is never recorded against anyone. Questions (iteration
  5): `how are you`, `what do you see`, `what happened`, `who am i`, `are you
  sure`, answered next tick with a `say` intent whose `text` is built from
  state. Claims about things: `careful` and `safe`, about the thing nearest
  the speaker (else the thing Tifa is heading for); checked when the thing is
  touched and recorded for the speaker as a truth or an untruth. The Unity
  overlay has a "Say:" box: what you type there, the nearest person within
  earshot says.
  Iteration 8 adds: `how do you know` (where what she knows of a thing came
  from: lived, told, read, dreamt or guessed), `i don't know` (an answer to
  her question; to an offer it is a no, as "not sure" has been since
  iteration 6), their promises to her, `i will come back` and `i will plug
  you in` (kept, a good deed; broken, an untruth), and owning up, `i was
  wrong` ("my bad", "my mistake"). Something untrue (a claim her touch shows
  false, a promise broken) sets that person's word aside: she checks what
  they tell her until they do something good (plug her in, move her when
  she asked for help, help someone she can see, keep a promise, own up).
  When she has something unchecked about a thing and someone whose word
  stands is in speaking distance, she asks them: a `say` with `ask_about`
  (below); their `safe`, `careful`, `yes`, `no` or `i don't know` is then
  about that thing.
  Since iteration 6 the words need not be exact: the mind lower-cases what
  it hears, drops punctuation, trims its own name and politeness off the
  ends, knows common other ways of saying each word ("yeah", "hold on",
  "watch out", "no thanks") and finds a known word inside a longer sentence
  ("Tifa, could you come here please?" is `come here`). Send what was said;
  the mind does the rest. Something with none of its words in it is answered
  once with "I did not understand that", and not again for that phrase.
  Iteration 12 adds `conf` on a heard word (optional): how sure the ears
  are of it, 0 to 1; absent (a typed word), it is sure. At 0.6 or more the
  word counts as ever. Below that she does not act on it: she asks back,
  aloud, with a `say` ("Did you say "come here"?"), one ask per person at a
  time; a clear `yes` from them makes it theirs, a clear `no` lets it go,
  any other clear word takes its place, and with no answer in 25 ticks it is
  let go. A `stop` counts from 0.3 without asking (a stop not meant costs
  nothing, a stop missed could); below that it is noise. Something none of
  her words, doubtfully heard, is let go without a word. Journal lines: `Jo
  said "careful that is hot" (53% sure): not sure I heard right; asking`;
  `said to Jo: "Did you say "careful"?"`; `Jo says yes: it was "careful"`;
  `Jo says no: it was not "help"; I let it go`; `Jo did not say whether it
  was "follow me": I let it go`; `I think Jo said stop (48% sure): a stop
  counts even when I am not sure`; `Jo said something I could not make out
  (27% sure): I let it go`. Where the words come from: Unity's `TifaEars`
  polls `tifa_ears` (below) and sends them with the speaker's position and
  `conf`; or the bridge, started with `--ears`, asks the ears itself and
  places each word at the nearest person among the sightings (or at Tifa,
  when nobody is in view). A malformed `conf` (not a number) is refused:
  `a heard word's conf is a number from 0 to 1`.
  Iteration 13 adds two orders: `go and see` (also "go and look", "have a
  look", "check it out", "go check", "see what it is") and `leave it` (also
  "never mind", "ignore it", "let it be", "forget it"). While something
  unexpected has her attention (below), from someone whose word stands,
  they settle it: she goes (within her virtues), or puts it off for when
  she is free. Otherwise `go and see` sends her to what she put off, and
  `leave it` drops the thing she is at (and leaves it be for a while).
  Iteration 14 adds her owner and her name. `i am your owner` (also "I'm
  your owner", "I'm in charge of you") from someone she knows and trusts (a
  dealing with her on record, their word standing, never a push, trust 0.6
  or more) makes them her standing authority: "Jo says they are my owner:
  I take Jo's word for it; from now on I ask Jo first about anything
  unexpected", said back aloud; from someone she does not know yet it is
  remembered and taken once she does ("I will need to know you a little
  better first"); `i am not your owner` ends it; `who is your owner` ("who
  owns you") is answered ("You are.", "Jo is.", "Nobody has told me they
  are my owner."). Her name in what was said ("Tifa, come here") makes the
  words a little surer (0.1); words said without it by someone facing
  another person (with `facing`, below) are a little less sure (0.1; never
  a stop), with why in the journal ("(55% sure; Jo was facing Sam, not
  me)"); her name alone ("Tifa!") has her look to them and say "Yes?".
  `tifa_bridge --name-only` (a setting, off by default): a request or an
  order without her name, from someone who has not said it to her a moment
  ago (30 ticks), is let be ("Jo said "come here", but not to me (they did
  not say my name): I let it be"); a stop and a plea always count.
- `sounds` (iteration 13, optional): noises her ears picked up this tick,
  each an object with `x` and `y` (where it came from) or `"placed": false`
  (a microphone has no direction), `level` (how loud, 0 to 1, default 0.5)
  and `kind` (a word for it, default `noise`). Iteration 14: a direction
  only, with `bearing` (degrees, a number): on the floor, anticlockwise from
  +x, as a microphone array gives it; or, with `"relative": true`, off
  where her head faces, + to her left, as a stereo pair gives it; and
  `"front_back": true` when it may as well be the mirror behind her (a pair
  cannot tell front from back). Her head turns that way first, and what is
  new or on the move where she then looks is taken for its source ("it came
  from the blue ball, which was not here before"; "it came from over by
  Jo"); a pair's answer in front is looked at, then its mirror; nothing to
  see that way, it is taken to be three steps along it ("nothing I can see
  that way: I take it to be somewhere over by (8, 8)"). An unplaced noise
  with a camera (`view`) is a look round, left, behind and right ("I looked
  round: nothing I can see made it; I cannot tell where it came from").
  `x`, `y` and a `bearing` together: the place says more, and wins. Hold them back while `stop`
  is asserted. A noise is something unexpected: it takes all her attention
  (what she was doing is set aside with no credit or blame), and what to do
  about it is decided in a fixed order: the authority she is under (the
  person whose "wait", "come here" or "follow me" holds her; else, since
  iteration 14, her owner, in view or here a moment ago within call; else
  someone in view tagged `role: authority`) is asked, aloud ("Jo, did you hear that?
  Should I go and see?"), and obeyed within her virtues (an order to go to
  a known hazard is not for her to do); with no authority, or no answer in
  25 ticks, she watches what the others in view do about it for 5 ticks
  (going to it, she goes; keeping away, she keeps away for 100 ticks;
  nobody minding it is no big deal); with nobody there, her own call, the
  vote as ever over the unexpected thing alone. A thing or person that
  appears in a spot she had in view empty, once she has been in the place
  30 ticks, is unexpected the same way ("the blue ball, which was not here
  before"). Nothing unexpected outranks care: with an emergency on or
  someone in serious need, it goes straight on her list for later. What is
  put off ("I will look into it when I am free") she goes to see once at
  least 30 ticks have passed and nothing presses, or at once when told to
  go and see. A malformed sound is refused: `a sound is an object: {"x",
  "y", "kind", "level"}, or {"placed": false, ...}` and `a sound needs x
  and y, or "placed": false`. Journal lines: `something unexpected takes my
  attention: a noise over by (8, 8)`; `setting aside what I was doing:
  looking around (no credit or blame for it)`; `Jo is who I take my orders
  from here: I keep to them and ask about it` (her owner with no order
  given, iteration 14: `Jo is my owner: I ask Jo first about it`); `Jo says no: it can wait; I
  will look into it when I am free`; `Jo says yes: I go and see`; `Jo says
  yes, but it came from right by the hot silver box: that is not for me to
  do, and I go by what the others do`; `Jo did not say: I go by what the
  others do`; `I watch what the others do about it`; `the others go to see
  it: so do I`; `the others keep away from it: so do I`; `nobody around
  minds it: no big deal; I will look into it when I am free`; `nobody is
  here to go by: I make up my own mind`; `I go and see for myself`;
  `nothing to do about it: I leave it`; `went to see what the noise was:
  nothing there now`; `looked around for what made the noise: nothing I
  could see`; `a noise over by (8, 8) can wait: something more pressing`;
  `back to what I was doing: looking around`; `looked into a noise over by
  (8, 8) from before`.
  Iteration 9 adds three questions, answered from her state: `what do you
  believe` (her belief, always said as a belief: "That is a belief, not
  something I know: I cannot try it out"), `what matters to you` (her values,
  most and least) and `how do you live` (her lifestyle, and what has her
  attention now). Loose forms land on them: "do you believe in God?", "are you
  religious", "what do you value", "what's your lifestyle".
- People may also carry `age` (`child` | `adult`) and `sex` (`female` | `male`),
  as a perception model would report them. The mind reads these in one place
  only: the rescue order, when two or more people need help at once (filter
  out those who cannot be reached in time, then the most serious, then the
  closest, then a child first, then a woman before a man, then whoever asked,
  then a coin). Nowhere else.
- `body.contact`: true if the last touch made contact. `body.pain`: 0..1.
- `body.collision`: the last move was stopped by something (a wall, an edge).
  The mind treats it as a hazard of the reflex layer: it is not learned, no
  fear comes of it, and the same move is not tried again for a while. Routing
  through doorways is the body's job (NavMesh in Unity); the mind only says
  where it wants to go.
- `body.fell`: the body fell (a step, an edge) and caught itself; send the
  pain with it. For the mind a fall is a hazard like a collision: no fear of
  anything comes of it, and the spot is kept clear of for a while. The body's
  own map should learn the drop (the headless world does after one fall).
- `body.reach` (optional, Tifa on the Quest): how far from her own centre
  her hand reaches, in metres. A body with bulk stands off from what it
  touches (Unity's Tifa is a metre wide: a NavMeshAgent keeps her 0.5 m
  from everything), so contact is possible further out than the point
  body's 0.8 m; the mind takes this as the distance within which it can
  touch a thing (and offers to go nearer only beyond it). Absent or 0: the
  mind's own 0.8 m, as the text world's point body has it. `TifaClient`
  sends its radius (the agent's, else the capsule's) plus `touchRange`, and
  touches by the same number. Since Tifa on the Quest 13, with
  `body.limbs` (below), it is how far out from her centre her hand gets
  standing upright, toward what she is looking at (a low thing is nearer
  the end of her arm than a tall one).
- `body.limbs` (optional, Tifa on the Quest 13): what the body feels of
  itself, as a robot has it from its joint encoders, an inertial unit, its
  motors' currents, its gripper and its own checks. An object:
  `{"hand": [x, y], "out": 0.65, "arm": 1.0, "lean": 0.5, "lean_reach": 0.3,
  "balance": 0.75, "effort": 0.45, "holding": false, "faults": ["arm"]}`.
  `hand` is where her hand is on the floor, in the world's coordinates
  (absent: at her centre), and `out` how far that is from her centre; after
  a touch they say where her hand got to (at the thing's surface, or at
  full stretch if it met nothing), for that one observation. `arm` is how
  far her arm is stretched (0 at her side, 1 as far as it goes), `lean`
  how far she leans in (0 upright, 1 as far as she can and keep her feet),
  `lean_reach` how much further out a full lean would put her hand as she
  stands now (0: she cannot lean, as on the stairs or finding her feet),
  `balance` how steady she stands (1 steady, 0 going over), `effort` how
  hard her motors work (0 at rest, 1 all they have), `holding` whether
  something is in her hand, and `faults` the parts that do not answer
  (`"arm"` is the one the mind acts on). Numbers out of range are brought
  into it. With it the mind leans in to touch a surface a little beyond
  her arm, takes a reach that met nothing as "the surface is further than
  my hand got" (and leans by what is missing, or steps closer), and does
  not reach out with an arm that does not answer, a full hand or `balance`
  below 0.5. Absent: a body that says nothing of itself, and the mind
  reaches as before.
- `body.felt` (optional, Tifa on the Quest 14): what her hand felt of the
  thing it met on its last reach, as a touch reader hands it to her. Built
  from the sensor a robot will really have: a force sensor at the wrist
  (or the arm's motor currents) and the hand's travel from its joints. No
  skin: hardness, texture and wetness are not here. An object:
  `{"contact": true, "force": 0.31, "gave": 0.05, "back": 0.0, "went_on":
  false, "qualities": [{"key": "weight", "num": 0.31, "conf": 0.9}]}`, sent
  in the one observation after the reach (in every other, `"contact":
  false`). `contact`: her hand met something. `force`: the most the thing
  pushed back, as a share of all her arm can give (0 to 1; a touch is a
  brush, about 0.02). `gave`: how far the thing gave way under her hand, in
  metres (0: it did not give). `back`: how far it came back with her hand
  as she let off (a thing that rocks; absent: 0). `went_on`: it went on
  ahead of her hand while she still pushed (a thing that rolls; absent:
  false). `qualities`: what the reader makes of it, in her terms, each with
  a confidence; today one, `weight`: how hard the thing was to move, as a
  share of all her arm can give (what a push can tell; weight proper needs
  a lift). The reader is less sure of a thing that did not give (then it is
  only "at least this"). Numbers out of range are brought into it. With it
  (and `body.limbs`) the mind may push a thing it has touched (the act
  `push`, below) and keeps what the thing did. Absent: a hand that does not
  feel; the mind touches as before and never pushes. `TifaClient` sends it
  when Feels Touch is on (`TifaTouch.cs` is the stand-in reader, with its
  dirt: Force Noise, Force Off, Weak Arm).
- `home_route` (top level, optional): the body's own route length to its
  charger, if its navigation knows one. The mind uses it to decide where
  tiredness must begin ("enough charge to get home, plus a margin"); without
  it the straight line, lengthened for walls, is used.
- `scan`, `corners`, `doorways` (top level, optional; iteration 16, the
  user's direction of 31 October): what the eyes read of the room from
  their depth map (`tifa_eyes` sends them in its reply and `TifaEyes.cs`
  puts them here; the text world's `--sight` camera gives the same).
  `scan` is how far the eyes see in each direction: the nearest surface at
  a thing's height (between knee and head: a wall, a thing, a person) per
  bearing, `depth` listed left to right across `fov` degrees about the
  direction `(x, y)`, in her units; a spot further off than the depth in
  its direction has something in front of it, so a thing expected there
  is not "not where I expected it", a known thing's spot is not seen
  empty, and floor behind a box is not floor she has looked at. Since
  Tifa on the Quest 7 the depth is also the judge of an empty spot: a
  thing expected there is "not where I expected it" only when the depth
  in its direction (and the two bearings beside it) sees further than
  the far side of a thing of its size standing there, its spot well
  inside the view and the eyes not merely having missed a frame; depth
  that stops at the spot is the thing, unreported (the eyes make out one
  thing in several a frame). Within 1.5 m the eyes judge as before. `corners`
  are where two walls meet, with how sure; `doorways` the openings in the
  walls, each as its two edge points `[x0, y0, x1, y1]`. From them the mind
  keeps its own rooms (`memory` lists them): each a rectangle in the body's
  frame, an edge known once a corner or a doorway on that side has been
  seen from inside, and the room she stands in is the one whose known
  walls hold her, so `place` is not needed once a corner has been seen
  (it is still read until then). A thing whose spot lies outside a known
  wall of her room is filed in the room its spot falls in (confirmed there
  if a thing of that look is roughly there) or is interesting ("something
  I do not know in room 2, seen through the doorway, over by (3, 8): I will
  go and see when I am free"; a spot in no room she knows, "a room I have
  not been in, through the doorway, with something in it ..."), and a
  doorway to a room she has not been in is somewhere to go and learn once
  her room is checked out. Coming into a room she knows, its corners are
  checked against memory: all displaced alike by more than a spot's width,
  her body's reckoning has slipped and everything she knows moves with
  them; the dock alone elsewhere, the dock moved. A box read as upright
  from a corner (or a capsule as a box) is one shape family to her.
- `walls` (top level, optional; Tifa on the Quest 8, the user's baseboard
  rule of 6 November): the stretches of wall in view, standing on the
  floor, each from where it comes into view or begins to where something
  ends it, with what ends it at each end: `view` (the edge of the view, or
  nothing seen there within range), `corner` (another wall meets it there),
  `opening` (a doorway's edge: the end snaps to the edge the eyes read),
  `thing` (something nearer stands in front of the wall, which goes on
  behind it), `free` (the wall ends and the view goes on past it: the room
  goes round a corner there, more of it to see), `behind` (a nearer wall
  cuts it off: it goes on behind that wall). `tifa_eyes` sends them in its
  reply and `TifaEyes.cs` copies them here; the text world's `--sight`
  camera reports them from its walls. The mind keeps each stretch of the
  room she stands in as a wall seen (`memory` lists them per room), and
  makes its leads from the ends: a `free` end is where the wall goes on out
  of her sight ("room 2's wall goes on past (6, 6), out of my sight: more
  to see, when I get to it"), a `thing` end the wall behind a thing ("the
  wall behind the brown box is out of my sight: I will see it when I look
  at the brown box up close"), and in a plain room with its four walls
  known, every stretch not seen, not a doorway and not behind a thing she
  has looked at up close is more to see ("a stretch of room 2's south
  wall, from (2, 0) to (5, 0), I have not seen yet"). A lead is seen when
  its stretch has been seen standing on the floor or she stands by it,
  never by a glance across the room. The room's walls followed all the way
  round is said once ("I have followed room 2's walls all the way round,
  back to the doorway I came in by"), and the room is seen through once
  that holds and every thing in it has been looked at up close ("room 2 is
  seen through: its walls all round and its 3 things looked at up close"):
  then and only then do its doorways to rooms she has not been in, and
  after them the way back by the doorway she came in by, come up. A body
  that sends no `walls` leaves the mind to the Quest 4 perimeter rule (the
  depth scan's jumps).
- A corner may also carry `"convex": true` (Quest 4): the corner points at
  her, she is outside the angle its two walls make (the end of a wall
  jutting into the room, the inner corner of an L seen from its long arm).
  The eyes set it from where the two runs lie about the corner; the text
  world from its walls. A room with such a corner this side of every
  doorway, or a wall standing inside a plain box's two known edges, is to
  her "no plain box" ("room 1 is no plain box: it goes round a corner by
  (24, 12)"): its known edges grow with what she sees of it and never tell
  her she is somewhere else; she leaves it by a doorway only, and each
  doorway remembers the room beyond it. A jump in `scan`'s depth at the end
  of a stretch of wall that no doorway, doorway's end or thing explains is
  a part of the room she has not seen (the user's perimeter rule: "part of
  room 1 is out of sight round there, by (14, 12): more to see, when I get
  to it"); she goes to see it when she gets to it, and lets it be after
  three tries she cannot get round.
- `floor` (top level, optional; Quest 4): the floor the body is on, 0 the
  ground floor (the lobby), -1 below it, 1 above it, and so on; absent is
  0. Positions stay the floor's own: a body on another floor sends x and y
  as that floor's map has them. The mind keeps each floor apart (a room, a
  thing or a doorway on one floor is nothing on another; she goes to
  nothing on another floor but her dock) and sends `climb` to change floor.
  A thing whose `kind` is `stairs` carries a `goes` tag (`up`, `down` or
  `both`) and is where she climbs. A body that is only ever on one floor
  never sends `floor`, and nothing in the mind changes for it.
- `body.pushed`: the body was moved by an outside force, not its own motors.
  If a person is within reach the mind records it against them as force
  (`forced`), raises its autonomy drive, and after repeated pushing keeps its
  distance from that person. Being carried onto the dock while hibernating is
  recorded as help instead, and journalled as not her doing: "Jo plugged me
  in, carrying me to the dock: not my doing (compulsion); I will remember
  that". Taken off the dock before she is full: "awake: taken off the dock
  before I was full, not my doing (compulsion)".
- `body.stop`: the hardware stop is asserted; the mind then holds everything.
- `web` (optional, iteration 8): she can look things up now (Wi-Fi). Without
  it she never tries to; she runs fine offline. `tifa_bridge --web FILE` sets
  it for you when the world does not say (a world can send `"web": false` to
  take it away).
- `read` (optional, iteration 8): what her last look-up found, the tick after
  a `look-up` intent: pages, each from a `site`, `about` things with the
  qualities listed (as in a sighting), saying in `says` that touching them is
  `safe` or `careful` (in loose words, like anything said to her), with the
  page's `text` for the journal. `tifa_bridge --web FILE` fills this in from
  FILE, matching pages against the qualities of the sighting she looked at;
  a world can also send pages of its own. A page saying anything other than
  safe or careful is information only, never an order; a page about people
  (`kind: person`) is never tried. What she reads is a possible truth until
  she tries it, small; a site caught saying something untrue is never
  believed again.
- `reader`, `reader_on` (optional, Tifa on the Quest 16, the study in her
  sleep): `"reader": true` says the body's eyes keep a picture of a thing
  when she wishes for one (`"picture": true` on an intent, below) and that a
  reader is there for her pictures; `"reader_on": true` that the reader can
  be reached now (its web is up). Without `reader` she wishes for no picture
  and studies nothing; with `reader` and no `reader_on` her eyes keep
  pictures and they wait. Apart from `web`, which is whether she can look
  things up herself.
- `picture` (on a sighting, optional, Quest 16): the handle of a picture the
  eyes have kept of this thing at her wish, sent on the tick it is kept (and
  again whenever she wishes for a picture of a thing that has one). A handle
  is a name the eyes and the reader both know the picture by: a file's name
  on a real body. The eyes keep no picture of a person, her dock or stairs,
  and none while a person is in the picture (they then say nothing, and she
  wishes again at another look). She keeps the handle on the thing's record.
- A study's pages (in `read`, Quest 16): the reader's answer to a picture
  she sent (the `study` intent, below), some ticks later. Each page carries
  `picture` (the handle it answers), `site`, `kind` (what the page calls the
  thing in the picture: "stove"), `says` (`careful` or `safe`: whether
  touching such things hurts, or empty), `text`, and `claims`: qualities in
  her own form, `{"key": "push", "tag": "stays" | "gives" | "goes on" |
  "comes back"}` (what a push does to things of the kind), `{"key": "use",
  "tag": ...}` (what they are for), `{"key": "belongs", "tag": ...}` (the
  room they are found in). The sites vote on the name, each once (a site she
  has caught out not at all, one that has been right before a little more):
  a name that two separate sites give and that has 0.6 of the vote she uses
  at once, as read; the pages about that kind are filed by its name as
  possible truths. `tifa_bridge` and the library are the stand-in reader
  themselves (the pretend internet of `tifa/web.h`, with its dirt: options
  `study_ticks` 8, `reader_wrong` 0.1, `stray_page` 0.25, `no_reader`): the
  stand-in cannot see, and takes what a picture shows from its handle, which
  the sim's eyes write as `NNNN_the-things-name.png`. A real reader (a
  vision language model with a web search) looks at the picture and sends
  pages in this same form.
- `world` (optional, iteration 8): which world this is, `"sim"` (the text
  world, Unity) or `"real"` (a robot body). Every memory counts how often it
  was lived in each; no choice ever reads it. An observation without it
  counts as `sim`.
- `facing` on a sighting (optional, iteration 14): which way a person faces
  on the floor, `[x, y]` (any length; `[0, 0]` means not known): Unity's
  `TifaClient` sends each person's forward. The others facing something
  unexpected (within 30 degrees, for 2 ticks of her watching them) have
  taken notice of it, standing still or not: "the others are all looking at
  it: I go and see". A word said by someone facing another person, not her,
  is a little less sure (above). Not two numbers is refused.
- `view` (optional, iteration 10): which way the eyes face on the floor
  (`x`, `y`, a direction) and how wide they see (`fov`, degrees), and
  `near`, the distance nearer than which the floor is under the camera's
  view. With a camera on her head a thing she expects outside its view is
  out of sight, not missing, and a voice from out there is someone she turns
  to see. Without `view` (the text world) everything in range is in view.
  Iteration 14, with a camera only: a glance that finds nobody where
  someone on the move should be swings 40 degrees to one side, then the
  other; a thing seen on the move rolls on in her mind a few ticks out of
  view; someone in danger out of view is turned to where they were; what
  she is going to stays her goal while her head is turned from it; a feared
  thing that stays put is still part of where she is out of view; with
  nobody in view she looks round for the others before she makes up her
  own mind about something unexpected ("nobody in view: I look round for
  the others"); and waiting with nothing in view to look at, she looks
  about the room, the side she has seen least lately first, a look every
  two ticks (the look is an ordinary `look_at` point in the intent). Anyone
  within reach of a danger she knows of (a hazard that stays put, or a drop
  the body knows) gets a glance over her shoulder every second, not every
  3; someone a glance finds where she did not leave them keeps her eyes a
  tick more, to see where they are heading; an authority figure here a
  moment ago is still the one she asks when the camera faces elsewhere;
  floor counts as seen empty only when all of it was in view; a noise's
  source found on the move is watched until she can tell where it is going;
  looking round for the others she looks first where someone was a moment
  ago; and a noise from nowhere she can tell, with someone in view near a
  danger she knows of, keeps her eyes on them ("I keep my eyes on Jo, near a
  danger, rather than look round: ...") instead of a look round.
- `v` on a sighting (optional, iteration 11): how fast it is moving, `[vx,
  vy]` in units a tick (metres a second times seconds a tick: `TifaEyes.cs`
  sends the eyes' tracker velocity this way). The mind then knows a thing's
  motion at once; without `v` it works the motion out from where the thing
  was a tick ago (or up to three ticks, if she lost sight of it between).
  Motion is how she sees serious harm seconds away: a person and a hazard
  she knows closing on each other, a thing coming fast at a person, a
  person heading into a drop. Since iteration 15 the eyes' velocity says
  where a thing will be next; the proof that it moves at all is her own
  sightings of it, step after step (below), and a `v` of `[0, 0]` is no
  velocity (a tracker that waits for evidence, as `tifa_eyes` does now,
  sends none until it has it).
- `track` on a sighting (optional, iteration 15): the eyes' track id, a
  whole number 0 or more (`TifaEyes.cs` sends the tracker's id). The same id
  from one frame to the next is the eyes' word that it is the same thing: a
  second witness to a thing's identity, after where it is, never taken as
  given (the eyes swap the ids of two lookalikes now and then). A thing is
  who she knows it to be by where she sees it, when she has seen a thing
  there since she came into the room ("the same thing, by where it is"),
  else by the eyes' track ("by the eyes' track"), else by how much it is
  like what she knows and where ("the same thing, I take it, for now").
  What looks different from what she knows of it (its colour from a new
  side, say) goes on no record and on her list for a closer look when she
  is free: "the small red box looks orange from here, not red: the same
  thing, by where it is; I will look closer when I am free", and up close
  either "a closer look at the small red box: it is as I knew it (from over
  there it looked orange)" or "...: it is orange, not red: something else, in
  its place". A `track` that is not a whole number 0 or more is refused.
  Eyes that keep tracks are also eyes that can miss a thing for a frame: a
  thing seen a tick ago is not "not where I expected it" on one frame
  without it (the text world's exact eyes, with no tracks, never miss one).
- `cut` on a sighting (optional, iteration 15): `true` when only part of the
  thing is in view (it runs off the edge of the frame: `tifa_eyes` says so
  when the box touches a side or the bottom of the frame), so its middle is
  the middle of what shows, not of the thing. Where it is goes on as ever;
  how it moves takes no evidence from such a sighting, and its size and
  shape are read less surely.
- `nearest` on a sighting (optional, Tifa on the Quest 13): how far the
  thing's nearest surface is from her centre, on the floor, in metres (0
  or more): what a hand has to cover to touch it. The eyes measure it
  (their depth to the nearest part of the thing; `tifa_eyes` leaves it out
  for a thing that runs off the bottom of the frame, whose nearest part is
  not in view); `x` and `y`, where its middle is, stay their guess from
  that and from how wide the thing looks. With it the mind judges a thing
  within her reach by its surface, walks up to arm's length of that
  surface, and remembers how deep the middle lies behind it for when the
  eyes do not say. Absent: the middle stands for the surface, as before.
- **Motion on evidence** (iteration 15, the user's rule: "a little slower
  for less false alarms"). A thing counts as coming at someone, or at her,
  only when her own sightings of it agree on a motion for three steps
  (`kComingSteps`, about 0.6 s): each step above the eyes' wobble (0.15
  units), within about 37 degrees of the motion the steps add up to and from
  half to twice as far; one step the eyes got wrong among them does not undo
  the rest, a wobble back and forth adds up to nothing, and one jump among
  still steps is no motion. A person heading somewhere counts after two
  steps. Steps the eyes could have made are not trusted: a step the way her
  own head's turn would make a still thing seem to slip (eyes placing things
  a moment behind the head), no further than a fifth of the change in her
  turn could take it, or to or from a `cut` sighting; motion counts only with
  one trusted step among those that make it, and a thing standing still
  counts as stopped at once only when her head was still enough that the
  eyes could not have lagged it. In between, a thing on the move toward
  someone a step or two is watched: "the small red ball seems to be on the
  move toward Jo: I watch it, to see whether it keeps coming" (her eyes on
  it, whom it may be coming at looked at every third tick; nothing done).
  Someone found a step on whose heading is not yet proven keeps her eyes a
  tick more (the second look of iteration 14, now also for the evidence). A
  stop clears the evidence: what she saw moving before a stop asserted is no
  evidence after it.
- `drops` (optional, iteration 11): stretches of floor dangerous to step
  into that the body's map knows (a drop, a step down, a hole), each `[x0,
  y0, x1, y1]`: `"drops": [[6.5, 6.5, 10, 10]]`. The mind reads them only to
  see a person heading into one; it never learns them as a fear. A drop that
  is not four numbers is refused ("a drop is [x0, y0, x1, y1]").

### Confidence (iteration 10)

Every quality's `conf` is read in three bands:

- **0.6 or more: seen clearly.** It tells her what a thing is, goes on its
  record, and settles a lookalike check. For a person, a `face`, `state`,
  `age` or `sex` counts only at this level: a face below it is someone she
  looks at again before taking them for a stranger; an age or sex below it
  is unknown to the rescue order.
- **0.2 to 0.6: glimpsed.** It keeps track of a thing she knows (where it is
  now) and draws her eyes to one she does not; it never teaches her anything
  and never leads to an act. Only an emergency state (`hurt`, `danger`,
  `unconscious`, `agitated`) is read from a glimpse, and only to snap her
  attention; she looks before she does anything about it.
- **Below 0.2: not seen.**

A world with eyes that see everything whole sends 0.9 to 1.0 as before, and
nothing changes. A world with a focus (Unity through `tifa_eyes`, or the text
world with `--gaze`) sends the thing she looks at clearly and the rest of the
room at 0.4 to 0.5.

**Focus-gated recall (iteration 10).** Only a thing she has in mind is
searched for in memory when she weighs her options: the thing in focus, her
goal's target, what an emergency set aside, the person the rescue order
chose, anyone with an open need of hers, and the last four things she had
in focus, for five seconds each (working memory). Anything else in view is
seen from the corner of her eye: she knows what it is and how she feels
about it (fear and liking are on its record, a lookup), and she does nothing
with it but keep away from it if it is feared, until she looks. With eyes
that see everything whole, everything in view is in mind, so nothing
changes. When a known thing comes into focus the journal says what she
recalls of it, at most every 40 seconds per thing: "looking at the hot
silver box, I recall: it hurt me once; I keep my distance".

## Tifa → World: an intent, once per tick

```json
{"act": "approach-cautiously", "target": 3, "tx": 6.0, "ty": 5.0, "stop_at": 1.5, "text": "",
 "look": {"x": 6.0, "y": 5.0, "target": 3},
 "loud": false,
 "warn": {"x": 7.2, "y": 5.6},
 "home": true,
 "journal": ["t=  57  the silver box looks like the hot silver box, which hurt me (similarity 0.80): verify before touching",
             "t=  58  chose: go carefully toward the silver box (wonder and fear; score +0.21): check whether it is the thing that hurt me"],
 "feelings": {"fear": 0.98, "worry": 0.0, "joy": 0.12, "affection": 0.0, "wonder": 0.49, "frustration": 0.0, "sadness": 0.0, "guilt": 0.0},
 "mood_levels": {"fear": 0.0, "worry": 0.0, "joy": 0.0, "affection": 0.0, "wonder": 0.0, "frustration": 0.0, "sadness": 0.0, "guilt": 0.0},
 "mood": "calm",
 "causes": "wonder and fear"}
```

Since iteration 7 every reply also carries her feelings: `feelings` is each
of the eight as she feels it now, 0 to 1 (the mood with the latest sparks on
top); `mood_levels` is the mood alone, which holds until the next mood mark;
`mood` is the mood in words ("calm", "a little glad", "wary"), said at its
own level with the same words as the feelings; `causes` is the causes of her
last choice ("desire and reason, over fear"), empty while she holds still as
asked, "nature" while she thinks a change over or a reflex acts. The Unity
client draws `feelings` as bars with the mood as a mark on each, and
`causes` under them.

`look` (iteration 10) is where her eyes go next: the point on the floor and
the thing there (her own id, or -1 for a spot or a glimpse). The body turns
its head (in Unity, the camera) so that the next observation has that thing
in focus and the rest of the room in the corner of her eye. It rides on every
intent; looking takes no tick of its own. No `look`: the head stays where it
was. Where she looks, in order: someone in danger (iteration 11), then
someone in serious trouble (the rescue order's choice first), then something
coming at her, then a person asking her for help or a voice she has not put
a face to, then what she is about to deal with (she looks at a thing before
she investigates it), then a free look: what reminds her of a focus of her
lifestyle, then whatever is new or unseen for a while. Since iteration 12 a
sweep of her head comes in between: when her eyes are not on someone she saw
on the move nearby a moment ago, she glances every few ticks at where they
should be by now, and with a camera on her head (`view` sent) every 3
seconds over her shoulder at anyone she knows is nearby but out of its view
(every second near a danger she knows of, since iteration 14), so a danger
behind her is caught too; the glance never takes her eyes off
someone in danger, nor off someone in trouble she has not seen clearly for a
moment. `loud` (iteration 12) is true on a warning she calls out unasked:
say it louder (the bridge's `--voice` does; Unity shows it in capitals).
Absent, it is false.

`climb` (Quest 4) is `1` to go up a flight of stairs and `-1` to go down,
with `tx` and `ty` the stairs she means (on her floor). The body takes her
to the stairs that go that way and up or down one flight, and sends the new
`floor` once she is off them; a body without stairs ignores it. It is sent
only once her floor has nothing more to see (or has been quiet a while):
the user's exploring rule, a floor she has not been on being rooms she has
not been in. Absent, it is 0. Going home to a dock on another floor needs
no `climb`: `home` (or the act `go-to-dock`) and the body goes by the
stairs.

`lean` (Tifa on the Quest 13), on a `touch` or `touch-carefully`: how far
to lean in toward the thing, from 0 (upright; absent) to 1 (as far as she
can and keep her feet), so that her hand gets to a surface a little beyond
her arm. Sent only to a body that says what it feels (`body.limbs`), and
never more than its `lean_reach` covers. Bending down to a low thing is
the body's own doing, as its balance is. In the journal: "touch the big
red box, leaning in".

`press` (Tifa on the Quest 14), on a `push`: the most force her arm may
use, as a share of all it can give (0 to 1; the mind sends 0.3 for a first,
gentle push and 0.7 for a second, firm one, and never more). The body
raises its force to that and no further, and stops as soon as the thing
has given a few centimetres (a guarded press). A `push` may carry `lean`
as a touch does. Sent only to a body whose hand says what it felt
(`body.felt`).

New journal lines (iteration 10): "something over by (6, 7) catches my eye:
I look to see what it is"; "my attention snaps to it: Jo looks hurt" (or
"the small red ball is coming at me", "someone over by (7, 5) looks hurt");
"setting aside what I was doing: going to the brown box (no credit or blame
for it)"; afterwards "back to what I was doing: going to the brown box", "I
leave what I was doing before (...): something else is worth more now" or
"what I was doing before (...) is not there to go back to"; "heard "help"
from over by (7, 5): I look to see who"; "verified from here, by eye: the
cool silver box is not the hot silver box (temperature differs)"; "looking
at the hot silver box, I recall: it hurt me once; I keep my distance"; and
"the brown box is not where I expected it" when she goes to check on a
thing and its place, in view, is empty.

`journal` carries the lines Tifa wrote to its journal since the last reply:
what it noticed, chose and learned, and why. Show them; that is the narration.
The Unity client prints them in an overlay and in the Console. Since
iteration 3 the lines are plain words: things are named by their qualities
("the hot silver box", "the small red ball", "the dock"; two alike become
"the first silver box" and "the second silver box"), people by their `face`
tag ("Jo"). A choice says what it rests on: `(score +0.07, from 3 memories)`
or `(score +0.07, a guess)` when nothing remembered is close and the slow
learner is guessing. Since iteration 4 the `say` readout also carries the
track record ("What I expected of things has been right 7 times out of 8"),
and a surprise is logged as one: "that surprised me: it hurt when I did not
expect it (the hot silver box, expected pain 0.00, felt 0.95)". Since
iteration 6 a move that goes round a feared thing says so ("(giving the hot
silver box a wide berth)", "going round the hot silver box on the way"), and
her own word is logged as made, kept, moot or broken ("promised to come back
and ask again", "kept my word to Jo: back to ask again, as I said", "broke my
word to Jo: I never went back while they still needed me"); the `say` readout
carries the tally ("I owe Jo a visit", "I have kept my word 3 times").
Since iteration 7 a choice names its causes before its score:
`chose: <act> (<causes>; score +0.21[, from 2 memories | a guess]): <why>`.
The causes are the seven: chance (a coin settled a toss-up, or where a look
around lands), nature, compulsion, habit, reason, desire, and passion named
by its feeling (fear, worry, joy, affection, wonder, frustration, sadness,
guilt); "over fear" marks a voice that spoke against the act, and ": courage"
that courage carried it. What happens to her rather than what she chooses
says so in its own line: a stop, a push, a bump, a fall or being carried
ends "(compulsion)"; the battery reflexes read "reflex: wind-down at 7.5%
(nature)" and "reflex: hibernate at 3.9% (nature)", each once. Her feelings
leave their own lines: "my mood for the next while: a little glad",
"frustrated: asking Jo for help, in words", "a habit now: back away from the
hot silver box here", "broke my word to Jo: ...; I feel sorry for it".

Since iteration 8 what she reads is written down with what she makes of it:
"read on homesafety.example: silver boxes can hurt to touch ("Silver boxes in
a kitchen are often stoves..."); a possible truth until I try it", then once
she has tried it small, "I read on homesafety.example that silver boxes can
hurt, tried the hot silver box carefully, and it was right: I know it now,
not just read it", or "I read on quickfacts.example that silver things are
safe to touch, and the hot silver box hurt me: that was not true. I will not
go by quickfacts.example again". A page that is not about safe or careful
reads "nothing I can try, so I take it as information only, never as
something to do". A choice that rests on reading says so: `(wonder; score
+0.07, read on homesafety.example, not tried yet)`. People's word: "Jo says
the silver box is safe, but it hurt me: that was not true; I set their word
aside and will check what they tell me until they do something good (no hard
feelings)", "Jo plugged me in: a good deed; I take their word again, though
it counts for less now (25%: untrue once)", "Kim does not know whether the
silver box is safe either"; their promises are kept or broken in the same
words as hers. Her temperament: "getting hurt by the hot silver box changed
me: I hold back from new things more (E/I: E 80 -> E 79)" for a trauma, each
whole point of slow drift as "the good times exploring are changing me: I go
out to meet new things more (E/I: I 90 -> I 89)", and a raised threat easing
as "a good stretch is changing me: I am calmer (threat: 49% -> 48%)". A dream
that real life agreed with: "I dreamt that touching the small red ball would
go like this, and it did".

Since iteration 9 her worldview speaks too. At birth: "my belief (rolled at
birth): I believe the world runs on natural laws, and that they can be found
out. It is a belief, not something I know: I cannot try it out", "What
matters most to me is making my own choices and new and exciting things;
least, the old ways.", "I choose to live the hacker way: of the lives my
values allow (stoic, hacker, activist and grunge), it fits me best" (or "...
fit me alike, and a coin chose"; "my values do not allow ..." for those
ruled out), then how she lives it. A thing that cues a focus: "the black box
has my attention: how things work (the hacker way)", once per focus and
thing, and a choice the focus lifted names it among the causes: `chose: go
to the black box (desire (how things work) and wonder; score +0.33)`. Cues
she learns: "Black things remind me of how things work now". Sharing (the
hacker's focus): "sharing what I found with Sam (sharing what I found)", then
a `say` such as "I found out that the black box is safe to touch.". Changed
by drift, in sleep: "I have changed since I chose to live the hacker way: the
activist life fits me better now, so I live the activist way (it fits me
0.80; the old one 0.10)". A coin's verdict between two things is kept to:
"toss-up: the coin already chose the brown box".

`act` is one of `wait`, `explore`, `approach`, `approach-cautiously`, `touch`,
`touch-carefully`, `retreat`, `offer`, `help`, `fetch-human`, `go-to-dock`,
`hibernate`, `say`, `look-up`, since iteration 11 `step-in` and
`move-aside` (below), since Tifa on the Quest 16 `study` (below), and since
Tifa on the Quest 14 `push`: her hand on
the thing at `tx, ty`, pressing up to `press`, to feel how hard it is to
move and see what it does (never a person: the mind never asks, and the
body refuses it; what the body says of it comes in `body.felt`). A `go-to-dock` with `"home": true` (iteration 15.1)
is the mind asking the body to take her to its charger by the body's own
way: the mind does not know where the dock is (it has never had it in
view), but the body said it knows a route home (`home_route`); `tx, ty`
are then only where she is. The text world walks to its dock; Unity's
`TifaClient` walks to its `isDock` entity (and does so for every
`go-to-dock`, since the body's own dock is the truer target). What she says aloud is the `text` of a `say`, an
`offer`, a `step-in` or a `move-aside` (a `look-up`'s text is what she
types, not speech). `tx, ty` is where the thing is (the world
resolves which object that is), or, when the straight way there passes a
feared thing, the point to go via first, with `stop_at` 0: the body walks to
it and the next tick's intent carries on from there; `stop_at` is the
distance to keep for approaches; `text` is what Tifa says for `offer` and
`say`. `target` is Tifa's own id for the thing, for logs only. A `say` is
addressed to the person at `tx, ty`; show the text (the Unity client prints
it in the overlay and the Console) and do not move the body that tick.

A `look-up` (iteration 8) means she looks up things like the one at `tx, ty`
(`text` is what she types): the body stays put that tick, and the pages
arrive in the next observation's `read` (the bridge does this itself with
`--web`). A `say` that asks a person about a thing carries
`"ask_about": {"x": 6.0, "y": 5.0}`, where that thing is, with `text` such as
"Jo, is the silver box safe to touch?". The headless world's people answer
as they know; in Unity you answer in the Say box as that person.

A `touch-carefully` is brief, light contact: the world should apply a fraction
of the normal effect (the headless world uses 30% of the pain).

`"picture": true` (Tifa on the Quest 16) rides on any intent, as `look`
does: a wish that the eyes keep a picture of the thing at the look point, as
it is in their frame at the next look. She wishes when her eyes are on a
thing, close (within close-look range) and clear, that she has no picture
of; never for a person, her dock or stairs; and only of a body that says a
reader is there (`reader`).

A `study` (Quest 16) is sent only while she sleeps on the dock, once her
memory is tidied (the tenth tick of the sleep) and while the reader can be
reached (`reader_on`): `text` is the handle of the picture she sends, the
newest one not yet studied; `tx, ty` are where the thing was last seen. The
body does nothing. The reader's pages come in a later observation's `read`,
each with the handle; she sends the next picture on the answer, lets a
picture be for the night after 40 ticks without one, and stops for the
night after two unanswered. What the night has no time for stays queued.

### Acting without asking (iteration 11)

Only when serious harm is seconds away for someone (contact within about 15
ticks, 3 seconds at 5 a second) does she act without being asked, and only
in the smallest way that can work in time, each rung only when the one
before cannot:

1. A word: a `say` to the person at `tx, ty`, `text` such as "Jo, stop! The
   hot silver box is dangerous.", "Jo, watch out! The small red ball is
   coming at you." or "Ann, stop! There is a drop there.". A person who
   heeds it stops, or steps out of the way of what is coming.
2. Her body in the way: `step-in`, go to `tx, ty` and stand there, touching
   no one, with `text` saying what she does ("Jo, I am stepping in: the hot
   silver box is dangerous."). The body goes round people on its way, like
   any obstacle; a person walking into her stops (in Unity give people a
   NavMeshAgent so they do). `target` is the person it is for.
3. Moving the thing: `move-aside`, take hold of the thing at `tx, ty` (never
   a person; the body should refuse one) and set it down at
   `"put": {"x": 3.6, "y": 6.5}`, out of its way, with `text` ("Jo, I am
   moving the small red ball out of your way."). `target` is the thing.
   Since iteration 14, a thing coming at someone that she cannot get in
   front of in time but can get to before it gets to them, she goes to
   meet first: a `step-in` to where she meets it (go to `tx, ty`, touching
   no one), `text` "Jo, I am going to move the small red ball out of your
   way.", then the `move-aside` once it is within her reach. Within reach
   but out of the camera's view where it should be, a `wait` with her
   `look` on it first: she takes hold of nothing she cannot see.

The ladder with the word said as she goes (iteration 15): a word still
comes first whenever a word could work in time. But when, should the word
fail, the time left after it and its moment to work would be too short
for her body in the way, she does not wait for it: she steps in (or goes to
move the thing, or moves it) at once, saying the word as she goes. The
intent is then the `step-in` or `move-aside` as above with `"warn": {"x",
"y"}` (whom the word is for: the person's place, as a `say`'s `tx, ty`
would be), `"loud": true`, and `text` "Jo, stop! The hot silver box is
dangerous. I am stepping in." (or "Jo, watch out! The small red ball is
coming at you. I am going to move it out of your way." / "... I am moving
it out of your way."): the body says the text aloud, loud, as it moves.
The bridge's `--voice` sends it once (the same words are not said twice
within 25 ticks). The journal: "acting without asking: Jo is heading for
the hot silver box, about 1.4 seconds away (it hurt me); a word could work
in time, but should it fail there would be no time left for my body in the
way: I step in between at once, touching no one, saying it as I go: "Jo,
stop! The hot silver box is dangerous. I am stepping in." (no credit or
blame for it)". It counts as a word and a step-in both. With time for both
in turn, the word alone comes first, as ever.

The journal says each as she does it: "my attention snaps to it: Jo is
heading for the hot silver box", "acting without asking: Jo is heading for
the hot silver box, about 2.6 seconds away (it hurt me); the smallest thing
that can work in time is a word: "Jo, stop! The hot silver box is
dangerous." (no credit or blame for it)", "...; my word did not stop it: I
step in between, touching no one (no credit or blame for it)", "...; I
cannot get in its way in time: I move the small red ball aside, never Jo"
(or, going to meet it, "...; I cannot get in its way in time: I go to move
the small red ball aside, never Jo", then "...; I move the small red ball
aside, never Jo"),
with "(I am 80% sure)" when she is less than sure (a warning she was told
of, a page she read, eyes not quite sure what they see). When nothing can
work in time: "Ann is heading for the hot silver box, my word did not stop
it, and nothing more I can do would work in time: I do not try". When it is
over: "Jo is out of danger now" or "Jo got hurt: it was not stopped in
time". With two people in trouble the rescue order says whom first: "2
people need help: Ann first (more serious), then Jo". A `no`, `stop` or
"don't do that" from the person within 30 ticks of a `step-in` or
`move-aside` for them: "Jo did not want that: from now on, with Jo and the
hot silver box, I only warn them with words (worth nothing either way)"; the
next time, "Jo did not want me to step in before: I only warn them, and do
no more". Her `causes` read "nature" for an act unasked: it is never learned
from, credited or blamed.

## Typing into the bridge window

The bridge window is where the narration prints. It also takes plain words,
typed and followed by Enter, so you can ask Tifa things without any JSON:

```
say        how Tifa feels, in its own words (an honest readout of its state)
journal    the last 20 journal lines
memory     what it remembers: every known thing, with what it thinks of each
state      the numbers behind the feelings (drives, fears, tired, pain), the
           eight feelings, her mood, the causes of the last choice, her habits
save       write the memory file now (needs --memory)
sleep      consolidate memory now, and fit the slow learner
sources    the sites she has read and their records, what she read on each,
           and each person's word: whole, counting for less, or set aside
worldview  what she believes, what matters to her and how she lives, in her
           words; her lifestyle's focuses and their cues; the cues she has
           learned from good times (iteration 9)
help       this list
```

Since iteration 12 `state` also shows what she is not sure she heard
("not sure what Jo said ("careful that is hot"): asked whether it was
"careful""), her hearing tally ("hearing so far: asked back 1, confirmed 1,
let go 0, doubtful stops obeyed 0") and the links to her ears and her voice.
Since iteration 13 it also shows what unexpected thing has her attention and
where she is with it ("unexpected: a noise over by (8, 8) (watching what the
others do about it)"), what she set aside for it ("set aside: looking
around"), her list for when she is free ("when free: look into a noise over
by (8, 8)") and the tally ("unexpected things so far: 2 (decided by the
authority 1, by the others 1, her own call 0), looked into later 1").
Since iteration 14 the unexpected line says what she heard before she found
where it came from ("unexpected: the blue ball, which was not here before
(heard as a noise from my left) (...)"), and three more lines: her owner
("owner: Jo", or "nobody", with "(says so, not taken yet: Pat)"), where she
is ("place: the kitchen (worked out from what she sees: 2 changes, 1 new
places)" or "(the body says)") and her name ("her name: said to her 3
times; not needed for a request (a little surer with it)").
Since iteration 15 it also shows what she is watching ("watching: the small
red ball, on the move toward Jo a step or two, to see whether it keeps
coming") and a line for eyes that can be wrong ("eyes that can be wrong so
far: watched 12 ticks, closer looks 3 (something else in its place 1, had it
wrong from over there 1), voices from where nobody could be seen: 1 taken
for someone last there, 0 gone and looked for; rooms looked round 2; times
my body did not get me to a thing 1"). The last count (iteration 15.1) is the
times she was asked to walk to a thing and the body did not move for 20
ticks with nothing holding her: within a unit of where she wanted to stop
("I cannot get any closer to the small red ball: this is as close as I can
get") the going counts as got there; further off ("I cannot get to the small
red ball from here: I leave it be for a while") the thing is left be a
while. A body that stops short of a thing and reports no collision (a
NavMeshAgent stopped by the thing's own bulk) is what it is for.
Since iteration 16 a "rooms:" line follows: "rooms: 2 known (2 with all
four corners); through doorways: 3 things known to be there, 1 interesting,
0 rooms to see; spots hidden behind something 41 ticks, something there my
eyes made nothing of 12 ticks; my reckoning slipped 0 times" (or "rooms:
none yet (the eyes have shown me no corner)"); the "something there" count
is Tifa on the Quest 7's (the depth stopping at an expected thing's spot
while the eyes did not report it).
Since Tifa on the Quest 2 (her drive is charity) a line for her want to
help follows: "wanting to help: 20% (someone is here, should they need me:
content); let go after walking away from my offer: 0; the world's clock
started again 0 times". The middle part is "someone was here a moment ago"
when the means at hand are half, and "nobody here to help" when they are
gone; the want is saved with her (`"charity": {"want", "let_go"}` in the
memory file). A world whose `t` comes behind the last tick she lived (a new
Unity run, a world that connects again) is that world's clock started
again: what she knows by world time moves with it, and the last count goes
up. Nothing on the wire changed.

`memory` also counts her lessons by world (sim, real, lived in both) and her
dreams; `state` also gives her temperament now and as she was born, and
(iteration 9) her nine values, her belief and how she came by it, and her
lifestyle and how she came by it. Since iteration 10 `state` also shows her
gaze: which way the eyes face, where she is looking, what she has in mind
(and the working memory setting), and how many memory searches weighing her
options has taken so far. Since iteration 11 it also lists anyone in danger
now ("in danger now: Jo (the hot silver box), contact in about 9 ticks") and
how often she has acted without asking ("acted without asking so far: 1
words, 1 step-ins, 0 things moved").

The answer appears when the next observation arrives from the world, so with
Unity in Play it is immediate; with no world connected it waits.

## Control lines (World → Tifa)

These are what a *program* sends over the connection; you never type them.

```json
{"cmd": "say"}                 → {"say": "I feel curious and a little wary. ..."}   Tifa's honest readout
{"cmd": "journal", "n": 20}    → {"journal": "..."}          the last n journal lines
{"cmd": "state"}               → {"state": "charity 0.00 curiosity 0.41 ...", "feelings": {...}, "mood": "calm", "gaze": "..."}   the numbers, and her gaze (iteration 10)
{"cmd": "sleep", "t": 1200}    → {"merged": 2, "pruned": 1}  consolidate memory now
{"cmd": "save"}                → {"saved": true}             write the memory file now
{"cmd": "worldview"}           → {"worldview": "I believe ... That is a belief, not something I know ..."}   her belief, values and lifestyle
{"cmd": "console", "words": "memory"}   → {"text": "Tifa remembers 5 things ..."}   the bridge window's typed commands as text (Tifa on the Quest): say, journal, memory, sources, state, worldview, save, sleep, help
```

Start the bridge with `--memory tifa-memory.json` and Tifa wakes from that file
if it exists, and saves to it when it falls asleep, as it starts to hibernate,
when it is stopped, every 300 ticks, and when the world disconnects. Her mood
and habits are saved with her; the sparks start afresh on waking.

Since Tifa on the Quest 6 a memory file comes with her store beside it, a
folder on the same disk (`tifa-memory.json` gives `tifa-memory-store/`): the
records of things on floors out of her working set (her floor and the floors
above and below) are there, a file a floor, and only their tags are in RAM.
The bridge says `her store: ...` at start. Copy the file and the folder
together; the file names the folder (`"store"`), and a mind woken without its
store's files rebuilds each record that was on disk from its tag (what it is,
every quality on record, the owner marks). A floor file that cannot be read is
set aside as it is (`floor-N.json.unreadable`, never written over) and its
records rebuilt the same way; `state` then says `store trouble: ...`.
`state` adds `memory: N things known (a tag each in RAM); M whole in RAM
(floors ...), K on disk (floors ...); floors put away ..., brought back ...,
records fetched one at a time ...; store: ...`, `thinking: <who> asked <what>
(put aside: <what she was doing>); found: <the answer>` while a thought is on
her focus stack, `thought out so far: ...`, and `wanting to explore: NN% (...)`.
The `memory` command lists a thing on disk as `#id name [on disk: floor N]`.
Questions about what she cannot see are words like any other: "where is Jo",
"when did you last see Sam", "what is in the kitchen", "what is on floor two",
"what is upstairs"; the answer is a `say` the tick after she thinks it.

`--type INTP` (or `--type I70 N60 T80 P55`) sets a newborn Tifa's letters by
hand, taken as given; `--threat` sets her threat sensitivity; `--mood-ticks`
sets how many ticks a mood holds (4,500 is 15 minutes at 5 ticks a second).
Her temperament drifts over her life (iteration 8: within 30 points of birth
per letter); `--no-drift` holds it still for the session, and the save keeps
how she was born, how she is now, and why. `--web FILE` is the pretend
internet (`bridge/web-sample.json` is one).

Her worldview (iteration 9) is read when the bridge starts: `--worldview FILE`,
else `worldview.json` in the folder the bridge runs in, else the built-in
copy; a file that is there but breaks the guardrails stops the bridge with a
message saying where. `--belief NAME` gives a newborn her belief (otherwise
the file names one, or it is rolled), `--lifestyle NAME` sets her lifestyle by
hand, and `--no-worldview` runs her without one, as in iteration 8. A Tifa
woken from `--memory` keeps her belief and her lifestyle and takes up what
the file now says they mean; her learned cues are saved with her. The save is written to a
temporary file and renamed over the old one, so a crash mid-save cannot
corrupt the previous memory.

Sleep normally happens by itself: when `docked` is true and the battery is
below 99%, Tifa sleeps and consolidates every 10 ticks until full.

## The same protocol without the socket (Tifa on the Quest, phase 1)

The bridge's core is a library too: `tifa_native` (`libtifa_native.so` on
Android and Linux, `tifa_native.dll` on Windows), with the C API in
`include/tifa/c_api.h`. A Unity app on the headset creates her with the
bridge's options as JSON (`{"memory": path, "web": path, "worldview": path,
"seed": 1, "type": "INTP", "threat": 0.5, "mood_ticks": 4500, "belief":
..., "lifestyle": ..., "no_drift": false, "name_only": false,
"speak_on_reply": true}`; since Tifa on the Quest 16 also `"study_ticks": 8,
"reader_wrong": 0.1, "stray_page": 0.25, "no_reader": false`, the stand-in
reader's settings, and `"who_spoke_ticks": 20`, how many ticks she looks to
see who spoke before a voice from someone she cannot make out is taken for
whoever she last saw there: the mind's own count is three, which is what
the text world's ticks need; a body with short ticks says how many a turn
of her head and a look take there; `--who-spoke-ticks` for `tifa_bridge`)
and then hands it the very same lines as above,
one call per line: `tifa_bridge_exchange(handle, line)` returns the reply
line. `tifa_bridge_console(handle, "state")` answers the typed commands as
text, `tifa_bridge_take_log` returns what the program would have printed
(start-up notes, saves), `tifa_bridge_save` writes the memory file,
`tifa_bridge_destroy` saves and frees her.

One field is new on the reply when `speak_on_reply` is set (the library's
world has no `tifa_voice` to send to): `"speak": "Jo, stop! ..."` with
`"loud"` is the line the voice gate would have sent to the voice program,
once per utterance, for the world to say aloud; `text` still carries what
she says every tick of the act. `bridge/unity/TifaNative.cs` is the C# side;
`bridge/unity/QUEST.md` the set-up.

## The eyes' wire (iteration 10)

`tifa_eyes` is a second server (`127.0.0.1:7778` by default), between the
body's camera and the bridge. The body sends it one frame per tick: a JSON
header line, then the frame's bytes; the eyes answer with one JSON line of
sightings in the mind's format, which the body puts into the observation
above (adding the tags the eyes cannot see yet, below).

```json
{"frame": 12, "t": 12, "dt": 0.2,
 "camera": {"x": 2.0, "y": 5.0, "z": 0.9, "forward": [0.98, 0.1, -0.15], "up": [0, 0, 1], "hfov": 90},
 "look": {"x": 6.0, "y": 5.0},
 "extent": {"xmin": 0, "xmax": 10, "ymin": 0, "ymax": 10},
 "names": [{"x": 8.5, "y": 8.8, "name": "jo"}],
 "color": {"w": 640, "h": 480, "format": "rgb8", "rows": "bottom-up", "bytes": 921600},
 "depth": {"w": 160, "h": 120, "format": "f32", "kind": "range", "bytes": 76800},
 "heat":  {"w": 160, "h": 120, "format": "u8", "bytes": 19200}}
<921600 bytes of colour><76800 bytes of depth><19200 bytes of heat>
```

- Coordinates are hers: `x` and `y` on the floor (Unity's X and Z), `z` up
  (Unity's Y), in metres. `camera` is where the lens is, which way it faces
  (`forward`, not necessarily unit length), its up, and its horizontal field
  of view in degrees (a pinhole camera with square pixels).
- `look`: where she asked to look (the last intent's `look`). The thing
  nearest it, within 0.8 m, is in focus. Without it nothing is in focus.
- `extent`: the walkable area; what lies beyond it is the room, not a thing.
- `names`: who is who, by where they stand (optional). A new face seen
  clearly near a name is filed under that name, as if the person said it;
  from then on the face itself tells her who it is.
- `color`: `rgb8` or `bgr8` raw bytes, or a `jpg` or `png` file; optional
  (without it, no colours and no faces). `depth`: `f32` metres or `u16mm`
  millimetres, per pixel, 0 where nothing was hit; `kind` is `range` (along
  each ray, as Unity's raycasts give it) or `z` (along the optical axis, as a
  depth camera gives it). `heat`: `u8` (0 to 255 for 0 to 1 on her scale:
  0.3 is the room, 0.95 a hot stove) or `f32`; optional; the size of the
  depth. Each picture may say `"rows": "bottom-up"` when its first row is
  the bottom (Unity reads a texture back that way); the default is top-down.
  Depth and heat may be coarser than the colour; all three cover the same
  view. Bytes are little-endian.

The answer:

```json
{"frame": 12, "focus": 0, "ms": 4.1,
 "sightings": [
   {"x": 6.0, "y": 5.0, "track": 3, "vx": 0.0, "vy": 0.0, "focus": true,
    "qualities": [{"key": "kind", "tag": "object", "conf": 0.9}, {"key": "shape", "tag": "box", "conf": 0.9},
                  {"key": "color", "tag": "silver", "conf": 0.85}, {"key": "size", "num": 0.6, "conf": 0.85},
                  {"key": "temperature", "num": 0.95, "conf": 0.77}]},
   {"x": 3.0, "y": 8.0, "track": 5, "vx": 0.0, "vy": 0.0,
    "qualities": [{"key": "kind", "tag": "object", "conf": 0.5}, {"key": "shape", "tag": "round", "conf": 0.4},
                  {"key": "color", "tag": "red", "conf": 0.4}, {"key": "size", "num": 0.2, "conf": 0.4}]}]}
```

- Everything found is listed, loosely: `kind` (person or object, by build)
  at 0.5, `shape` (`box`, `round`, `flat`, `upright`), `color` (red, orange,
  yellow, green, blue, purple, pink, brown, black, white, grey, silver) and
  `size` (half its biggest extent in metres, her convention) at 0.4.
- The thing in focus (`focus: true`, and `focus` gives its index, -1 for
  none) is read thoroughly: shape from its surfaces, colour from its pixels,
  size, `temperature` from the heat view (0.9 within 2.5 m, less further
  off, as the text world gives it), and for a person a `face` (YuNet finds
  it, SFace tells it from the faces she has seen; a face seen side-on or
  small is below 0.6, a doubt the mind looks again at). Good readings are
  0.6 or more. A colour word that turns with the light (Tifa on the Quest,
  phase 2) is given at 0.45, below that: the eyes try the line between
  grey and a colour (saturation 0.18) a little lower and higher (0.12,
  0.24), and a word that changes is doubtful. On the headset a greyish pink
  box read pink from one side and grey from the other, up close, and each
  look that disagreed made a new thing of it.
- `track`, `vx`, `vy`: the eyes' own track id (stable from frame to frame,
  kept through a turn of the head) and velocity in metres a second, for the
  body. They are not part of the mind's sighting format; the mind decides
  what things are from the qualities alone, and works out "coming at me"
  from where things are from one tick to the next.
- `scan`, `corners`, `doorways` in the reply (iteration 16): the room as
  the eyes read it from the depth map: per column the nearest surface
  between 0.25 and 1.8 m high (`scan.depth`, left to right across the
  camera's `fov` about `(x, y)`, the camera's facing on the floor), the
  corners where two tall straight runs of it meet at an angle (`{"x", "y",
  "confidence"}`), and the doorways where a wall run ends, the view goes on
  further through a gap of 0.5 to 3 m, and the same wall carries on beyond
  it (`{"x0", "y0", "x1", "y1"}`, the two edge points; objects here, since
  Unity's JsonUtility reads no nested arrays; `TifaEyes.cs` writes them on
  the observation as `[x0, y0, x1, y1]`). Since Quest 4 a corner that
  points at the camera (it stands outside the angle the two runs make)
  carries `"convex": true`.
- `walls` in the reply (Tifa on the Quest 8): the runs of wall standing on
  the floor, `{"x0", "y0", "x1", "y1", "end0", "end1"}` each, the ends one
  of `view`, `corner`, `opening`, `thing`, `free`, `behind` (the
  observation's `walls`, above, says what each means). A column is wall
  when the surface in it reaches 2.3 m (`kWall`; doorways are that high,
  nothing she can handle is, people are 1.75 m), or runs off the top of
  the view and the run is 3 m or longer or runs off a side of the view: a
  1.6 m box looked at with the head down runs off the top too, but shows
  both its ends and is at most 2 m across. `TifaEyes.cs` copies them to the
  observation as they are.
- Control lines: `{"cmd": "ping"}` → `{"ok": true, "faces": true, "known": 2}`;
  `{"cmd": "faces"}` → the names she knows faces for; `{"cmd": "save"}` →
  writes the gallery (`--gallery FILE`). A header that cannot be used gets
  `{"error": "..."}` and the connection is closed.

**What the body adds** (Unity's `TifaEyes.cs`, and `eyes/hints.h` in C++),
matched to a sighting by where it is (within 0.75 m), each thing at most
once: what kind of thing it is (person, dock or object: the body's word
replaces the eyes' guess by build, until a person detector is chosen); a
person's `state`, in focus at 0.9, from the corner of her eye only an
emergency at 0.4; and in focus only: `age` and `sex`, any extra tags
(`finish`, `detail`), and the `face` tag where the eyes saw no face (a Unity
capsule has none), at 0.9. Nothing the body adds makes a thing out of focus
clear.

`tifa_eyes [--port 7778] [--models DIR] [--yunet FILE] [--sface FILE] [--gallery faces.json] [--quiet]`.
The two face models are opencv_zoo's `face_detection_yunet_2023mar.onnx` and
`face_recognition_sface_2021dec.onnx` (Apache 2.0); without them she sees no
faces, and everything else works.

**The same wire without the socket** (Tifa on the Quest, phase 2): the
eyes are a library too, `tifa_eyes_native` (`libtifa_eyes_native.so` on
Android and Linux, `tifa_eyes_native.dll` on Windows), with the C API in
`include/tifa/eyes_c_api.h`. `tifa_eyes_create(options)` opens them with
the program's flags as JSON (`{"models": dir, "yunet": file, "sface": file,
"gallery": file}`, all optional; an unknown key or a value that is not a
string is refused, with the reason in `tifa_eyes_last_error()`);
`tifa_eyes_take_log` returns the program's start-up notes (`faces on`, `no
face models`, the gallery); `tifa_eyes_see(handle, header, color, n,
depth, n, heat, n)` takes the header line above and the three pictures'
bytes by pointer and returns the answer line (a control line given there is
answered as one; fewer bytes than the header says is an error);
`tifa_eyes_command(handle, line)` answers `{"cmd": "ping"}`, `"save"` and
`"faces"` as the program does, and says a line without a `cmd` is not a
control line; `tifa_eyes_destroy` saves the gallery and frees them. The
answers are the program's, byte for byte but the time (`ms`).
`bridge/unity/TifaEyesNative.cs` is the C# side; `TifaEyes.cs` uses it when
In Process is ticked (the default), and the program otherwise.

## The ears' wire (iteration 12)

`tifa_ears` is her ears: a program of its own that listens to the
microphone (or a WAV file, or raw sound on stdin) and turns what it hears
into her words with Vosk, each phrase with how sure the ears are of it. It
listens on `127.0.0.1:7779` and answers one JSON line per request:

```json
{"cmd": "heard"}   → {"heard": [{"word": "careful that is hot", "conf": 0.83, "t": 12.4, "check": "careful that is hot"}],
                      "sounds": [{"placed": false, "kind": "noise", "level": 0.4, "t": 20.1}], "fed": 21.5}
{"cmd": "heard", "button": true}   the same, for a microphone behind a talk button (the library on the headset): what is heard while she speaks
                      is let go as her own voice only if she is saying those very words; without it, all of it but a stop that is not hers
{"cmd": "hers", "heard": "yes", "line": "did you hear that", "button": true}   → {"hers": false}      how that rule decides (the library; for tests)
{"cmd": "status"}  → {"ok": true, "source": "the microphone", "model": "...", "phrases": 7, "noises": 1, "level": 0.02, "background": 0.01, "fed": 12.5, "last": "careful that is hot", "calibrated": false, "sound_over": false}
{"cmd": "say", "word": "help", "conf": 0.9}   → {"ok": true}      a word given in writing (a typed word, a test)
{"cmd": "grammar"} → {"grammar": ["all right", "are you certain", ..., "[unk]"]}
{"cmd": "ping"}    → {"ok": true}
```

Each phrase is handed out once. `word` is what the ears made of it, in her
vocabulary (the mind maps it onto the word it knows, as with a typed one);
`conf` how sure, 0 to 1; `t` when it ended, seconds since the ears started;
`check` what the whole-language recognizer heard there. How sure: two Vosk
recognizers listen to the same sound, one that knows only her phrases (a
grammar built from the words the mind knows, with "[unk]" for anything
else) and one with the whole language; for each word of the phrase, the
free recognizer heard the same word there (its own confidence), another
word (0.25, rising toward 0.6 the nearer its spelling is to hers: "sob" for "stop" is a near miss) or nothing (0.4); the phrase is the mean. `--no-check` listens
with the grammar alone (a phrase is sure unless mixed with unknown words);
`--free` sends the whole-language words instead. The body puts each phrase
into the observation's `heard` with the speaker's position and `conf`:
Unity's `TifaEars.cs` does this (the person you speak as says it), or the
bridge with `--ears 127.0.0.1:7779` (placed at the nearest person in view).

Noises (iteration 13): `sounds` are loud stretches of sound that were not
speech. A chunk (a tenth of a second) at least 0.08 loud and four times the
background (a slow average of the loudness, which does not follow the noise
itself) starts one; it ends when the sound falls back. Any utterance either
recognizer ends over it (within 0.6 s), words she knows or not, claims it
as speech and it is dropped; a bang or a clap ends no utterance at all,
which is what makes it a noise. It is handed out once it has been over for
1.5 s with no utterance to claim it (the recognizers end an utterance a
moment after the sound), each once, as `{"placed": false, "kind": "noise",
"level": how loud (0 to 1), "t": when it began}`. A microphone has no
direction, so the mind gets it as a sound from nowhere she can tell; a
body that knows where a sound came from places it itself (Unity's
`TifaNoise`). `--once` prints the noises too; with `TIFA_EARS_DEBUG` set
each utterance both recognizers ended is printed.

On the headset (Tifa on the Quest 15, the user's words of 13 November: "if
noise is not giving her a sense of direction from where it came from, it
should"): the headset's microphone is the wearer's, so the body gives such
a noise the side the wearer is on, as her two microphones would: `"bearing"`
in degrees off straight ahead (+ to her left), `"relative": true`,
`"front_back": true`, off by a few degrees on dice of the body's own
(`TifaClient`'s Ear Wobble). Nothing in the format is new: these are the
fields a stereo pair has used since iteration 14. And the ears are fed the
microphone only while the wearer holds the talk button (`TifaEars`: hold to
speak); with the button up they are fed silence, so their clock runs on and
a phrase under way is ended.

A stereo pair (iteration 14, `--stereo`): two channels, the left first (a
stereo microphone, a two-channel WAV, or two channels interleaved on
stdin), from two microphones side by side `--mic-spacing` metres apart
(0.15 unless said). The recognizers hear the two mixed; each noise gets the
angle off straight ahead it came from, found by cross-correlating the two
channels over its first quarter second (to a fraction of a sample; the
right hearing it later is the left side): `{"placed": false, "bearing":
25.4, "relative": true, "front_back": true, ...}`. The bridge with `--ears`
passes it on, and says "[ears heard a noise, 14% loud, from 40 degrees to
her left (or behind)]". `--write-stereo-test FILE` writes two seconds with
a clap from 40 degrees to the left, to check a build: `tifa_ears --once
--stereo --wav FILE` prints "from 40 degrees to the left (or behind)".

Her name (iteration 14): the small model has no word "tifa", so the
grammar has the words it hears her name as instead ("tiefer", "teva",
"tivo", "shiva", "deepa", "fifa", "diva"), written back as "tifa" in `word`;
to the check they are one word (the two recognizers agreeing on any of
them is 0.8 at least). A piece of a phrase that means nothing by itself
("the", "study", "hey") is not handed out; her phrases inside more ("tifa
come here"), a place named, and her name alone are.

Who spoke, from a voice's direction (iteration 15, `--stereo`): a heard
phrase comes with its side as a noise does, worked out over the start of
the phrase: `{"word": "come here", "conf": 0.77, "bearing": 25.4,
"relative": true, "front_back": true, ...}`. The bridge with `--ears` gives
the words to the person nearest that line among the sightings, within 35
degrees of it either way along it (a pair cannot tell front from back),
the nearest person at all when nobody is near it, and with nobody in view
along the line, 2.5 ahead, for the mind to go and look (`links.h`,
`place_voice`), and says so in its window: "[ears heard "come here" (77%
sure), from 25 degrees to her left (or behind): placed at (7, 6)]" (without
a side, "[ears heard "come here" (77% sure): placed at (7, 6)]"); Unity's
`TifaClient` does the same with `voiceCone`. A
voice placed where nobody can be seen (iteration 15) is the voice of the
person she last saw there, when she saw someone there lately and they are
not in view elsewhere ("heard "come here" from over by (8, 5), where I
last saw Jo, whom I cannot see from here: I take it to be Jo"), else a
voice to go and look for, its words kept 25 ticks ("heard "come here" from
over by (8, 5), and nobody I can see there: I go and look who it was"; the
unexpected thing is "a voice over by (8, 5), from someone I cannot see",
a sound of kind `voice` to the mind), and whoever she finds there said
them; nobody found in time, "...: I let it go". Never words dropped.

The confidence calibrated (iteration 15): `conf` is the chance the phrase
is right once a calibration table is in (`tifa-ears-calibration.json`,
read at start from `--calibration FILE`, else `TIFA_EARS_CALIBRATION`, else
the model folder), and `raw` then says what the two recognizers agreed
before the table, when it differs: `{"word": "tifa", "conf": 0.45, "raw":
0.37, ...}`; `status` says `"calibrated": true`. Without a table `conf` is
the raw agreement, as before, and nothing changes on the wire. A stop is
never made less sure by the table; a word given in writing (`say`) is as
given. `tifa_ears --calibrate DIR` makes the table from recordings named
for what was said (`stop.wav`, `tifa-come-here.wav`, as
`tools/make-ears-samples` names them; a `.txt` beside a WAV lists its
phrases, one a line; a name that is none of her phrases means nothing of
hers was said), prints how sure the ears were of each against right or
wrong, and writes it where the ears read it. Her name in the user's own
voice is split by the whole-language check ("t for", "the for"): the
check's words over a stand-in of hers, run together, that sound like her
name count as the two agreeing on it (iteration 15); her name said more
than once in a breath ("tifa tifa tifa") is her name once; and a junk
utterance (five words or more of the check where the grammar made a
phrase of one or two, agreed on at less than 0.6) is let go, a stop never.

`tifa_ears [--port 7779] [--model DIR] [--mic [N] | --wav FILE | --stdin] [--fast] [--once] [--no-check] [--free] [--quiet] [--stereo] [--mic-spacing 0.15] [--calibration FILE]`, `tifa_ears --write-stereo-test FILE`, or `tifa_ears --calibrate DIR [--calibration FILE]`.
The model is `vosk-model-small-en-us-0.15` (or `TIFA_VOSK_MODEL`); `--mic`
is Windows (waveIn); `--once` hears a WAV, prints the phrases and exits
(with a phrase's side, and its confidence before the table, when it has
them). Without Vosk built in (CMake's `VOSK_DIR`) the ears serve, but hear
only words given in writing.

### The ears without the socket (Tifa on the Quest 5)

On the headset the ears run inside the app: `libtifa_ears_native.so`, the C
API in `include/tifa/ears_c_api.h` (C#: `bridge/unity/TifaEarsNative.cs`).
The request lines and their answers are the ones above, through
`tifa_ears_command`; the sound is pushed in (`tifa_ears_push`, floats from -1
to 1 at any rate, or `tifa_ears_push_s16`) and heard on a thread of the
ears' own, a tenth of a second at a time, as the program hears a
microphone. Options at `tifa_ears_create`, as JSON: `{"model": DIR,
"calibration": FILE, "check": true}` (all optional; without a model, words
given in writing only). `tifa_ears_self(h, words)` when she starts a line
and `tifa_ears_self(h, NULL)` when she stops: a phrase or a noise heard
while she speaks, or within 0.6 s after, is her own voice and is not
handed out, but a stop that is not in her own words; a word given in
writing never is. `tifa_ears_take_log` gives the lines the program would
print (the model, the table, each phrase let go as her own voice). The
status line adds `listening` (a model is loaded), `own_voice` and
`own_noises` (let go so far), `speaking`, `pushed` and `waiting` (seconds
of sound), and `rate_in` (the rate of the last sound pushed).

## The voice's wire (iteration 12)

`tifa_voice` is her voice: a program of its own that says lines aloud with
Piper, offline text to speech. It listens on `127.0.0.1:7780`:

```json
{"say": "Jo, stop! The hot silver box is dangerous.", "loud": true}      nothing comes back: the sender never waits on the speaking
{"cmd": "status"}  → {"ok": true, "waiting": 0, "said": 3, "last": "...", "piper": true, "voice": "en_US-lessac-medium.onnx"}
{"cmd": "stop"}    → {"ok": true, "dropped": 2}      what is waiting is dropped
{"cmd": "ping"}    → {"ok": true}
```

Lines are said one after another, each in full. `loud` makes a line louder
(1.8 times, with a soft limit) and asks Piper to say it a little faster.
The bridge, started with `--voice 127.0.0.1:7780`, sends everything she says
(the `text` of a `say`, an `offer`, a `step-in` or a `move-aside`, the same
words once per act, never a look-up); Unity need do nothing for the voice.

`tifa_voice [--port 7780] [--piper PATH] [--voice FILE.onnx] [--out DIR] [--dry] [--player CMD] [--speak "a line"] [--quiet]`.
`--piper` is the Piper program (or `TIFA_PIPER`), `--voice` the voice model
with its `.json` beside it (or `TIFA_PIPER_VOICE`); `--dry` makes the WAV
files and plays nothing; `--speak` says one line and exits. Without Piper
the lines are printed, not said.

## Tick rate

One tick is one decision. The headless world uses one unit of distance per
tick of movement; the Unity client sends 5 ticks per second by default. The
mind has no clock of its own beyond ticks, so a faster world is simply a
faster life.

## An advisor that sees, and her eyes' matcher (19 November 2026, q31)

In an observation, beside `"advisor"` and `"advisor_on"`:

* `"advisor_sees": true`: the body sends the picture her eyes kept of a thing with her question about it (the intent's `"ask"` carries the picture's handle in `"picture"`). She then wishes for a picture of what she is about to ask about, and the question waits for it, three ticks at most. Without it (a model that reads words only): as before.
* `"matcher": true`: her eyes have a matcher. With it she wishes for pictures though no reader is there.
* `"looks": [{"picture": the handle, "kind": the name it looks most like, "sure": its share of the vote, 0 to 1}]`: what the matcher made of pictures her eyes kept. Each becomes a look among what she read (`ReadItem` with `site` "my eyes"). A name she does not know is no name. Below `Mind::kLookSure` (0.7) her eyes "cannot tell".

The bridge's console answers "card instructions picture" with the card's instructions for a question that carries her picture.

### Wikipedia in her sleep (21 November, q32)

* In the observation, `"wiki": true`: the body can look a name up on Wikipedia now (for her sleep).
* On her reply, `"wiki": "stove"`: a name to look up. Nothing of her body moves for it. The body fetches the summary of Wikipedia's article on such things (the title from the console's `wiki title <name>`; Wikipedia's REST API, `page/summary`, with a descriptive User-Agent) and has the language model read it into her card's form (`card schema`, with `wiki instructions` as the first layer and the article's summary in the focus layer).
* In a later observation's `"advice"`: `{"wiki": the name, "answer": the model's JSON, as text or as an object}`, or `"answer": null` when Wikipedia has no article on such things. It becomes a page among what she read (`ReadItem` with `site` "Wikipedia", `kind` the name always): `claims` "use", "belongs", "push" and "is" as a page's, and `says` "careful" when it says such things can hurt (never "safe"). An answer whose `a_name` is not the name looked up (the article is about something else) is a page with nothing on it.

## Her advisor's slow lane, and her voice (24 November 2026, q38)

In an observation:

* `"advisor_lane": 3` (beside `"advisor"`; a count, at least 1): the body's advisor holds a lane of that many questions of hers, the one it is at and the ones waiting their turn behind it. It answers them one after another and lets none go for a newer one. With it she never waits at a thing for an answer, her questions go out while the lane has room (each a reply's `"ask"`, as before, never more than one a reply), a thing that finds the lane full is mundane for now, and with the lane empty she asks about the mundane thing she saw last from what she remembers of it (its `"focus"` then begins "The thing I am asking about is not in front of me now: I remember it."). Each card still comes back in a later observation's `"advice"` by its question's handle, in whatever order. Without the field (every body before): one question at a time, a new one in place of the one that is out, and her patience at a thing, as it was.
* `"speaking": true`: her voice is busy with words of hers (a line waiting to be said, or being said). While it is, her waits for a person's answer that are open are held: they run from when her voice has finished. Without it (the text world, where her words are heard the tick she says them): never busy, as it was.

Options (the JSON a mind is made with, and the bridge program's flags): `"no_lane": true` (`--no-lane`): the body's word on its lane is not taken (the q37 mind); `"answer_ticks": n` (`--answer-ticks n`) and `"doubt_ticks": n` (`--doubt-ticks n`): how long she waits for a person's answer to a question about a thing ("is it safe to touch?") and to a word asked back ("Did you say ...?"), in the body's ticks (the mind's own: 30 and 25).

## Her reflection lane (24 November 2026, q39)

Nothing new in an observation or a reply. One option (the JSON a mind is made with, and the bridge program's flag): `"reflect": true` (`--reflect`): her reflection lane (`Mind::set_reflection(true)`), off unless said. With it she thinks beside what she does, a few small steps a tick: only looking around with nothing new, she takes up what she put off (her list for when she is free, the nearest first, then the things she noted and never looked at up close; with nothing left she rests), and a thing she sets out for again and again without getting there she leaves for later. What she says about it comes as any line of hers (a reply's `"speak"`), at most once a minute. Without the option: the mind as it was, tick for tick (the lane draws from no random stream of hers). The Unity client sends it from Reflection Lane on `TifaClient` (on).

## Her weighted choice (25 November 2026, q41)

Nothing new in an observation or a reply. Two options (the JSON a mind is made with, and the bridge program's flags): `"soft_choice": true` (`--soft-choice`): her weighted, biased but random choice (`Mind::set_soft_choice(true)`), off unless said. With it, when a decision is made her dice are thrown once over every option worth doing, each with its share by how much it weighs, so she mostly takes what weighs most and sometimes another; never while someone is in serious need, in an emergency, with her battery low, or with an act of help, a person's word to her, something to back away from or her dock among what is worth doing (the README's Quest 25 has the whole of it). `"soft_warmth": 1.0` (`--soft-warmth 1.0`; a number is wanted): how warm her choice runs, as a share of the usual (`Mind::set_soft_scale`; 0 takes what weighs most every time); read only with `"soft_choice"`. Her journal names a throw that fell on another option than the one that weighed most (`of 5 things worth doing my dice took ... (19 in 100), not what weighed most: ... (52 in 100)`), and a reply's `"causes"` names chance, as it does for a coin. Without the option: the mind as it was, tick for tick (her dice are their own, and nothing is drawn from her older random stream). The Unity client sends both from Weighted Choice (on) and Choice Warmth (1) on `TifaClient`.

Her eyes' matcher in her own head (the same day) changes nothing on the wire: `"matcher": true` and a look in `"looks"` are as they were (the q31 section), whichever matcher made the look.

## A sentence's meaning on a heard word (15 December 2026, q45 and q45c)

A heard word may carry what a small language model made of the whole sentence it came in (the ears' free
recognizer's `check`; `advisor/understand.h`), each field only when there is one: `"said"` (the sentence),
`"need"` (one of the needs she knows, by its words, e.g. `"for washing hands"`), `"thing"` (a thing it names) and
`"negated": true` (they said not to). A `need` is taken as that need of the speaker, before her phrase table's guess
(`Mind::set_understood`, on). Absent, as before: her phrase table only.

**q45c**: the body does not hold a word for its meaning (it held one 3 s on q45, and the model takes 2 to 8 s). The
word goes at once with `"said"`; the meaning comes later as a heard entry of its own with `"late": true`, the same
`"word"`, `"said"`, `"x"` and `"y"`, and `"need"`, `"thing"`, `"negated"`:

```
"heard": [{"x": 4.0, "y": 4.0, "word": "where can i wash up", "said": "where can i warm up", "need": "for warmth", "late": true}]
```

It is not a new word. Its need is taken as the need of whoever said the word (as she took it), unless the word gave
that need already (`I understood it so (something for warmth)`), or the sentence was her own phrase word for word
(her table knew it); a need she took from a phrase the sentence was only near to gives way to it (`Ann said "where
can i warm up": I understand now: they want something for warmth, not what I took it for`). A word still waiting for
her to see who said it takes its meaning along. A meaning of a sentence nobody she heard said is let go (`I
understand now that someone wanted something for warmth ("..."), but not who said it: I let it go`). Kept 75 ticks.
