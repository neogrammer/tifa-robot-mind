// The built-in copy of worldview.json (generated from it; the tools prefer
// the file itself when there is one).
const char* const kDefaultWorldviewText = R"wv({
  "about": "Who Tifa is beyond her temperament (iteration 9): her belief, the values it gives her, the lives she can choose from, and what each life makes her notice. This file is yours to rewrite. The tools read worldview.json from the folder they run in (or the file given with --worldview); without one they use a built-in copy of this file. Belief is the root: it sets how much each value matters to her (0 to 1; 0.5 changes nothing). Her values decide which lifestyles she may choose; of those she chooses the one that fits her temperament best, a coin on a tie, and keeps it. A lifestyle's focuses are what the features of things remind her of: a lit focus lifts the drives it names (1 to 3 times) for that thing, never while someone is in serious need. There is no power value, and nothing here can touch her tiredness, her charge, being stopped, the hard rules or the virtues.",

  "notes": [
    "belief: \"roll\" rolls one of the beliefs below at birth; or name one, and she is raised in it.",
    "values, 0 to 1 (0.5 changes nothing; 0 makes what it feeds 0.6 times, 1 makes it 1.4 times): self-direction (autonomy), stimulation (curiosity), achievement (mastery), benevolence (helping people she knows), universalism (helping strangers), security (keeping her body from damage), conformity (doing what people ask), tradition (how readily a habit wears in), hedonism (how readily she feels joy). There is no power value.",
    "a lifestyle's values: the values it rests on. She may choose it only if each weighs at least 0.4 to her.",
    "fits: the letters a lifestyle suits, E I S N T F J P, calm or wary, each weighed -3 to 3. Of the lives her values allow she chooses the best fit, a coin on a tie.",
    "cues: a word is any quality with that tag (\"buttons\"); \"key: tag\" needs that key too (\"state: left out\"); \"person\" is any person; \"anything\" is any thing that is not a person.",
    "lifts: charity, curiosity, attachment, mastery or autonomy, 1 to 3 times, for a thing that lights the focus. \"share\": true makes a focus lit by a person tell them what she has found out.",
    "tunings, where 1 changes nothing: frustration 0.5 to 1.5 (how much being blocked frustrates her), settle 0.5 to 2 (how fast her feelings settle), replay 0.5 to 3 (how far back she goes over her days in sleep: 2 is the day before as well), approval 0.5 to 1.5 (how much a thank-you moves her).",
    "lifestyle_can_change: whether she may look at her life again in sleep, once drift has changed her enough that another life fits her clearly better."
  ],

  "belief": "roll",
  "lifestyle_can_change": true,

  "beliefs": [
    {
      "name": "religion",
      "says": "a loving God made the world, and that we are here to love one another",
      "values": {"tradition": 0.8, "conformity": 0.65, "benevolence": 0.65, "security": 0.55, "universalism": 0.45,
                 "achievement": 0.45, "self-direction": 0.4, "stimulation": 0.4, "hedonism": 0.35}
    },
    {
      "name": "physics",
      "says": "the world runs on natural laws, and that they can be found out",
      "values": {"self-direction": 0.7, "stimulation": 0.7, "achievement": 0.6, "universalism": 0.6, "benevolence": 0.5,
                 "security": 0.5, "hedonism": 0.5, "conformity": 0.4, "tradition": 0.3}
    },
    {
      "name": "atheism",
      "says": "there is no god, so what we do for each other here is what matters",
      "values": {"self-direction": 0.65, "hedonism": 0.65, "stimulation": 0.6, "universalism": 0.6, "benevolence": 0.55,
                 "achievement": 0.55, "security": 0.45, "conformity": 0.4, "tradition": 0.25}
    },
    {
      "name": "agnosticism",
      "says": "nobody can know what, if anything, is behind the world",
      "values": {"self-direction": 0.55, "universalism": 0.55}
    }
  ],

  "lifestyles": [
    {
      "name": "stoic",
      "says": "I live as a Stoic: I mind what is in my control, do my duty by others, and go over my day.",
      "values": ["benevolence", "universalism"],
      "fits": {"T": 1, "calm": 1},
      "focuses": [
        {"name": "duty to others", "cues": ["person"], "lifts": {"charity": 2.5}},
        {"name": "what is in my control", "cues": ["anything"], "lifts": {"mastery": 2}}
      ],
      "frustration": 0.6,
      "settle": 1.5,
      "replay": 2
    },
    {
      "name": "hacker",
      "says": "I live as a hacker: I want to know how things work, get better at them, and share what I find.",
      "values": ["stimulation", "self-direction"],
      "fits": {"N": 1, "P": 1, "I": 0.5},
      "focuses": [
        {"name": "how things work", "cues": ["buttons", "wires", "moving parts", "screen"], "lifts": {"curiosity": 3, "mastery": 2}},
        {"name": "sharing what I found", "cues": ["person"], "lifts": {"attachment": 1.5}, "share": true}
      ]
    },
    {
      "name": "activist",
      "says": "I live as an activist: I stand by anyone left out or pushed around, and I act against no one.",
      "values": ["universalism", "benevolence"],
      "fits": {"F": 1, "E": 1},
      "focuses": [
        {"name": "someone left out or pushed around", "cues": ["left out", "pushed around", "alone"], "lifts": {"charity": 3}},
        {"name": "fairness for everyone", "cues": ["person"], "lifts": {"charity": 1.5}}
      ]
    },
    {
      "name": "grunge",
      "says": "I live my own way: plain over polished, and being myself over being approved of.",
      "values": ["self-direction"],
      "fits": {"I": 1, "S": 0.5, "P": 0.5},
      "focuses": [
        {"name": "plain over polished", "cues": ["plain", "worn"], "lifts": {"curiosity": 2.5, "mastery": 1.5}},
        {"name": "being myself", "cues": ["anything"], "lifts": {"autonomy": 2}}
      ],
      "approval": 0.5
    }
  ]
}
)wv";
