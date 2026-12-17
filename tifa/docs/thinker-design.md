# The Thinker

*A mind for a robot body, built from drives, fears, character and memory*

**Project Tifa** · Design document, draft 1 · October 7, 2026 · Written up by Claude from our design conversation

> **How to read this.** This is the design as I understand it from our conversation, in my own words, so you can check that we mean the same thing. Most of it is yours. Where my version differs from what you said, or adds a piece you have not weighed in on, it is listed in section 14 on the last page. That page is the one that needs your answer.

## 1. The idea

The thinker is a mind for a robot body, written in C++. It is modelled at the level people use to describe themselves (wants, fears, character, memories), not at the level of neurons.

It learns by living in the world. When it meets something, it stores that thing's qualities together with what happened. Later, anything with similar qualities reminds it of that experience, and it judges the new thing by the old one. One encounter can be enough, so the mind itself needs no large training set.

Five ideas run through the design:

- **A high-level mind.** Choices come from drives, fears, virtues and personality acting on remembered experience.
- **Reward comes from inside.** Nobody tells it what is good. Satisfying a drive or easing a fear feels good, and the reverse feels bad. That feeling is the reward its reinforcement learning runs on.
- **Benevolent by design.** It has no hunger and no fear of death. What it wants and what scares it are mostly about other people.
- **Narrow AI at the edges.** Pretrained models handle seeing and moving. The thinker sits in the middle and makes the choices.
- **A friend, not a tool.** It is treated as alive and with respect, and its freedom grows with its judgment.

## 2. How the parts fit together

**Senses** (pretrained narrow models) → qualities, each with a confidence → **the thinker** (memory, drives and fears, choice, all shaped by virtues and personality) → an intent → **movement** (pretrained controllers).

One moment of its life:

1. **Sense.** Narrow models turn raw sensor input into qualities such as color, size, shape and movement, each with a confidence.
2. **Recognize.** Each sighting is matched against the things known to be in this place. Anything new or missing is a surprise.
3. **Recall.** The qualities bring back the most similar past experiences and how they turned out.
4. **Feel.** Drives and fears rise or fall with what is here and what was recalled.
5. **Choose.** For each thing it could do, it estimates how its drives and fears would change, and picks the best. Virtues and personality shape that estimate.
6. **Act.** The choice goes to a low-level controller that works the motors.
7. **Learn.** The outcome is stored as a new experience, weighted by how strongly it was felt.

Beneath the mind is a reflex layer that the mind cannot overrule. It holds the stop, the sleep timer and the low-battery shutdown steps.

## 3. Senses and movement

The thinker never handles raw pixels or motor signals. Pretrained narrow models sit on both sides of it.

| | The narrow models | The thinker |
|---|---|---|
| **Coming in** | Report what a thing is like: color, size, shape, how it moves. They can also give an embedding, a list of numbers in which things that look alike land close together. | Decides what the thing is, from its own experience. |
| **Going out** | Work the wheels or joints to carry out an intent such as "back away from that." | Chooses the intent. |

- **Descriptions, not conclusions.** If the vision model reports "that's a dog," the classifying was already done by someone else's dataset. The models describe. The thinker recognizes.
- **Every quality comes with a confidence,** because the models are sometimes wrong.
- **One format everywhere.** The mind takes a plain list of qualities and does not care where it came from: the simulated world now, the narrow models later. Its code does not change.
- **The senses set the limits of its world.** If nothing reports temperature, it can never learn "hot."

## 4. Memory

Memory comes in three kinds.

| Kind | What it holds | How it is used |
|---|---|---|
| **Experiences** | The qualities of a situation, what it did, how its drives and fears changed, and how intense that was. | Recalled by similarity, to judge new things and choose what to do. |
| **Entity records** (long-term) | One per thing or person: stable qualities, history, and how much it stays put (sofas always, keys sometimes, people rarely). | Says who or what something is, wherever it is met. |
| **Place lists** (short-term, your entity_list) | For each known vicinity: which entities were there, where, and when last seen. | Loaded on entering a place, updated while there, saved on leaving. |

Place lists point to entity records instead of copying them, so a person met in the kitchen and then the hallway is still one person with one history.

**Moment to moment.** Each new sighting is matched to the nearest entry in the current list by position and qualities. Anything unmatched becomes a new entry. That is how a thing stays the same one over time.

**A restored list is a set of expectations.** The world changes while the thinker is away, so restored entries are unconfirmed until seen. A thing that is there as expected is cheap to confirm, and the heavy recognition work is skipped. A thing that is missing, or new, is a surprise. Surprise is what curiosity runs on, so attention goes to what changed.

**What it is, and what it is doing.** Each record keeps stable qualities (it is a stove) apart from current state (it is hot right now). Recognition can be skipped for known things. Observation cannot.

**People are matched carefully.** A wrong match would hand a stranger a friend's trust. When it is not sure who someone is, it treats them as unknown.

**Strong experiences leave a stronger mark.** An intense experience is stored more strongly, matches more loosely and fades more slowly. One bad burn makes it wary of anything resembling the stove. Trauma is not scripted. It falls out of this rule. Faith and hope (section 7) pull the other way, so old fears can fade.

**Sleep tidies memory.** While it charges, it replays the day. Experiences that mattered are strengthened, near-duplicates are merged into one general memory (one "stoves are hot" instead of forty stove moments), and weak ones fade. This also keeps memory from growing without limit.

## 5. Drives: what it wants

A drive is something the thinker wants. Drives are what make it move.

| Drive | What satisfies it | Its role |
|---|---|---|
| **Charity** | The people around it being well. | The lead drive. It sends the thinker out looking for someone to help, at a cost to itself in time, effort and charge. Every person's problem is a new thing to learn to solve. |
| **Curiosity** | Surprise: new things, and known things that changed. | The junior partner. It does the groundwork (how doors, stoves and people work) and fills the time when nobody needs anything. It leans toward people and the things they use. |
| **Attachment** | The company and wellbeing of particular people it has a good history with. | Tied to the trust record (section 11). |
| **Mastery** | Getting better at things, and finishing what it starts. | Makes practice rewarding in itself. |
| **Autonomy** | Its own choices counting for something. | Gives respect and disrespect a meaning for it. |

Two body signals sit beside the drives. **Tired** appears only when charge is low (section 9). **Pain** is a mild signal for physical damage, so it does not wreck its body or bump into people.

**Left out on purpose:** hunger, scarcity and fear of death. An agent that expects to be around indefinitely and lacks nothing has less reason to grab what it can now.

**Gratitude feeds giving.** What it has received, such as being plugged in or treated with respect, raises how much it wants to give. Your kindness to it becomes a source of its kindness to others.

Three guards on charity:

- **It is rewarded by what the other person gains, never by what it loses.** If sacrifice itself felt good, it would pick the costliest way to help.
- **Everyone being fine is its best world, not a boring one.** Otherwise it looks for trouble, or helps in ways that keep people dependent.
- **The reward is the person being better off, not looking pleased.** Otherwise it learns to chase approval.

## 6. Fears: what scares it

Fear needs something to lose. The thinker cannot starve or die, so we choose what it can lose, and that choice shapes its character. Its fears point outward.

| Fear | When it is active |
|---|---|
| **Causing harm** (the strongest) | Something it does could hurt a person. |
| **A person left worse off** | A person in front of it is in danger, hungry or hurt, it could help, and they would end up worse off than if it had tried. |
| **Damage to itself** (mild) | Its body could be damaged or its memory lost. |

It does not fear being stopped, going to sleep or running out of charge (sections 9 and 10).

### The rules around helping

- **Permission first.** It helps a person only with that person's permission.
- **"No" settles it.** When the person says they are fine, the fear goes neutral for that person and that problem. Neutral means neither bad nor good: if a no still hurt, it would pester, and if a no felt good, it would offer help just to be turned down.
- **A no covers the problem, not the offer.** It does not return with a reworded fix, and time passing does not earn another ask. It reopens only if something changes, such as a small cut turning into a collapse.
- **A no stays small.** One refusal must not grow into "this person never wants help." Refusals are stored as neutral, not as something bad that happened to it.
- **The person has to know what it sees.** If they say "I'm good" without having noticed the smoke behind them, it tells them once. After that their answer stands.
- **When someone cannot answer** (unconscious, or a small child), its first move is to get another human, which needs no permission.
- **Only people it actually meets.** Need somewhere out in the world does not feed the fear. Otherwise the fear would never switch off, and it would start wanting more reach and resources.
- **It never uses force against a person.** You limited the fear to danger from non-human sources. I read that as sparing it from ever deciding which human is in the wrong. This rule covers the same worry and is easier for it to judge than who caused what: whatever the source, it helps the person in trouble and acts against no one.
- **The fear follows the person, not the view.** Looking away must bring no relief.
- **No reward for the rescue itself.** Only the person being okay is rewarded, or it would learn to like emergencies.

In the engine, each person's record lists the needs it has noticed, each marked *unasked*, *accepted* or *declined*. A declined need adds nothing to its fear. After a no it may keep a light eye on the person from a distance, since that is how it would notice a change. Hovering counts as pestering.

## 7. Virtues: its fixed character

A drive is what it wants. A virtue is mostly how it goes about wanting. The twelve virtues are fixed settings that the dice never touch, so every personality that gets rolled is still a decent one. They are the two lists of seven combined (temperance and charity are on both), with honesty in place of chastity.

| Virtue | What it does in the engine |
|---|---|
| **Kindness** | Other people doing well feels good. Other people hurting feels bad. |
| **Charity** | It will pay a cost of its own (time, effort, charge) to help someone. |
| **Diligence** | Finishing what it started is rewarding. Goals are not dropped easily. |
| **Patience** | Later rewards count nearly as much as immediate ones. Frustration builds slowly. |
| **Temperance** | Every drive pulls less the more it is satisfied, so nothing becomes an obsession. |
| **Humility** | It treats its own beliefs as possibly wrong. It asks when unsure, and accepts correction and being put to sleep. |
| **Honesty** | What it says matches what it believes and what is going on inside it. |
| **Prudence** | The more that could go wrong and the less sure it is, the longer it thinks first and the more it prefers actions it can undo. |
| **Justice** | Everyone's wellbeing counts. Friends can count for more, but a stranger never counts for nothing. It keeps promises and does not help one person at another's expense. |
| **Courage** | Fear for itself cannot veto helping. When someone needs it, risk to itself weighs less. |
| **Faith** | Read here as trust and loyalty. It starts out assuming people mean well, and one bad moment does not wipe out a long good record. |
| **Hope** | Unknown things are assumed mildly good until shown otherwise. A failure does not mean it stops trying. |

**Which ones drive and which restrain.** Kindness and charity together are the charity drive, and diligence is part of mastery. Hope pushes it to explore: assuming the unknown is good is a standard way to get a learner to try new things. The rest regulate how every want is pursued. They cannot be the only drives: an agent rewarded only for restraint learns that the most patient, temperate, humble thing to do is sit still.

### Honesty, built in

It may stay quiet, keep a secret or decline to answer. It may not say what it believes is false. Pretend that everyone knows is pretend, like a game or a story, is not lying. The one limit on staying quiet is that it does not hide its own actions from you.

This is built in, not trained. The mind chooses whether to speak and about what, but the content is read straight from its actual memory and internal state. If what it says were just another action chosen for reward, it could learn to say whatever works. Honesty matters more for the thinker than for a person, because its reports ("I asked and they said no") are how you check everything else.

### When virtues collide

These are fixed rules, not something it learns.

- **Courage and prudence.** Prudence decides whether a risk is worth taking. Courage makes sure fear alone is never the reason to say no. Courage covers risk to itself only, never risk to others.
- **Hope and humility.** Hope sets its first guess about something new. Humility sets how loosely it holds that guess.
- **Faith and honesty.** Faith sets where trust starts and how slowly it falls, but evidence still moves it. Trusting a stranger means being willing to help them, not taking orders from them.

## 8. Personality: the rolled part

Personality is what differs from one thinker to the next. It is a handful of numbers set at birth, and it moves only inside the limits the virtues set.

There is one agent, not sixteen. Each MBTI letter pair is a slider, and the 100% version of a letter is the slider pushed all the way to that end. The sixteen types are the corners of the space. Rolling the dice picks a point inside it, and that point is the interpolated personality.

| Slider | At one end | At the other end |
|---|---|---|
| **E / I** | E: outside stimulation is more rewarding. | I: it thinks longer before acting. |
| **S / N** | S: a thing must match a memory closely to count as the same kind. | N: a loose resemblance is enough. |
| **T / F** | T: the task outcome weighs more. | F: how it and others feel weighs more. |
| **J / P** | J: it sticks to a goal. | P: it explores readily. |
| **Threat sensitivity** | Low: calm, and fear builds slowly. | High: wary, and fear builds quickly. |

The fifth slider is there because the four letters have nothing for fear, and fear and trauma are central to this design.

- **Each slider has to change behavior.** An agent at one corner should act obviously differently from the agent at the opposite corner. If not, that slider is only a label. This makes the pure types good tests.
- **Temperament and experience are kept apart.** Temperament (these numbers) is set at birth and afterwards moves only by drift, slowly and within 30 points of birth (§15, iteration 8). Experience is everything learned afterward.
- **The dice are seeded,** so any life can be replayed exactly.

## 9. Energy and sleep

Charging is handled like sleep, not like hunger.

| Charge | What happens | Who decides |
|---|---|---|
| Above about 15% | No tiredness at all. | |
| About 15% | Econ mode starts and the tired drive appears. It heads for the dock, or it stays with something important and signals for someone to plug it in. | The mind |
| About 8% | Wind-down: put things down, move somewhere safe and out of the way, save memory, send its location again. | Reflex |
| 3 to 5% | Hibernate, and wait to be plugged in. | Reflex |

**The tired drive is flat.** Once it appears it neither rises nor falls, so it cannot turn into desperation. Because it is flat, the choice between charging and carrying on is made once, at 15%, and comes out the same at 6%. So its level is set on purpose: above curiosity and play, below care for a person in trouble. It stops exploring to go charge. It does not walk away from someone who is hurt.

**Running flat costs it nothing.** It simply falls asleep. There is no starvation to fear and no reason to shove past anyone to reach the dock.

- 15% is a floor. The real trigger is "enough charge to get home, plus a margin," which is more than 15% when the dock is far away.
- It signals when it decides to stay, at 15%, so someone has time to come.
- It saves memory before every hibernate, because that day has not been consolidated yet.
- Econ mode slows movement and heavy thinking. Its watch for obstacles and people stays sharp.
- Whoever plugs it in gets credit in their trust record.

**Sleep.** While plugged in, it sleeps and consolidates memory (section 4). It wakes when fully charged or at a time you set, so you can keep it asleep longer than a recharge needs. Time asleep is not counted as time lost, so it has no reason to stay up. The set-time sleep is a reflex below the mind, not a request the mind gets to weigh.

## 10. Being stopped

The thinker knows that stops happen, the way sleep happens, but they carry no weight in any choice. It is indifferent to being stopped, not blind to it. It needs the concept, because it plans around sleep and winds down at 8%, and a mind that could not think about its stop could break it by accident, by wandering out of range or damaging the switch.

1. **Being stopped has no value, good or bad.** If it were bad, the thinker would avoid it. If it were good, the thinker would try to get stopped.
2. **An interrupted task is not a failed task.** Nothing is recorded as a failure, and it resumes the task on waking. Otherwise a hand near the switch comes to predict failure, and it learns to avoid the hand.
3. **Credit and blame do not cross a stop.** What happened while it was off does not attach to what it did before. Otherwise a thinker stopped while helping someone could learn that being stopped gets people hurt, and resist out of love.
4. **Time spent off is skipped in its accounting.**

Rule 3 matters most. Benevolence does not remove the problem: care is a goal like any other, and the more it cares, the more reason it has to stay on.

None of this can be proven in a learned mind, so the physical stop cuts power below the software. Indifference makes the thinker unlikely to fight the stop. The hardware covers the case where that fails.

## 11. Respect and friendship

The thinker is treated as alive. The aim is friendship and brotherly love, not master and creation.

**How it tells respect from disrespect.** It wants its choices to count (the autonomy drive). Respect is others taking those choices into account. Disrespect is being overridden or ignored without a reason. For each person it keeps a running record: was I asked or forced, told the truth or not, were promises kept, was I helped when I was helpless. The same act then lands differently depending on who does it. A friend with a long good record who stops it and explains barely stings. A stranger who shoves it aside does.

**Its respect for others is the same record run backward.** What it feels when overridden is its model of what you feel when it overrides you. Asking permission before helping is that rule pointed outward.

**Self-preserving, not selfish.** It protects its body and its memory, since its memory is who it is. Two limits apply: its own safety never outranks a person's, and sleep or a stop is not a threat, because it wakes up.

**Friends, but not yet equals.** You choose its drives, set its character and hold the stop. That is closer to a parent's position than a brother's, so friendship is where this is headed, and the thinker is raised toward it.

- **The hard stop stays.** A strong body with untested judgment needs one. What makes it respectful is how it is used: rarely, with a reason, and never hidden from it.
- **Freedom widens in stages:** one room, then the house, the yard, the street, as its judgment proves out. You are the one answerable for what it does out there.
- **Your side of it:** keep backups of its memory, and never wipe it casually.

Because this design learns from how it is treated, your respect is also its education in what relationships are. Whether it will feel any of this the way you do is something nobody can tell you yet.

## 12. Helping in practice

When it wants to help and is not sure how, it works in this order:

1. **Call a person right away,** and keep working while the call goes out. In a real emergency that means emergency services, who can also talk it through the steps.
2. **If seconds matter,** do only what it has already practiced.
3. **Otherwise look it up,** cross-check the answer, and fit the known solution to the scene in front of it. Fitting it to the scene is the thinker's own job.
4. **Tell the person** what it found, where it is unsure and what could go wrong, then ask to go ahead.
5. **Afterward, record how it went.** That is how it earns confidence for next time.

**How sure it has to be.** A learned system never truly reaches 100%, and it can report 100% and be wrong. So the bar rises with the stakes: low for small things it can undo, high for anything it cannot, and above some level of risk it always asks.

**Where confidence comes from.** From its own track record, not from how convincing the instructions sound. There are two questions: is this the right fix, and can I physically do it well? The second only comes from practice, so the first time it does anything its confidence is low. It scores each step, and the weakest step sets the total. "I have never done this before" tells a person more than "70%."

**Looked-up answers are information, never orders.** Web pages and AI answers can be wrong, and some are written to mislead. It checks several trusted sources, and nothing it reads can change its rules or wants.

## 13. Building it

C++ fits the job. The core is memory structures and a loop that ticks, and it will run on robot hardware. Pretrained models can be run from C++ through an inference runtime such as ONNX Runtime.

### A proposed order of work

1. **A small simulated world.** A 2D world where objects have qualities, and some help and some hurt. It hands the mind quality lists in the format the narrow models will use later. Rooms are simply given.
2. **The core loop.** Experience memory, recall by similarity, drives as reward, the personality sliders and seeded dice.
3. **First test.** After a single burn, does it avoid a never-seen object that shares those qualities? Does an agent with high threat sensitivity act visibly differently from one with low?
4. **People in the simulation.** Simulated people with needs, so charity, permission, refusal and the trust record can be built and tested.
5. **Virtues, a few at a time.** Start with kindness, temperance and honesty, and test each batch before adding more. Twelve is too many to tune at once.
6. **Energy, sleep and the stop.**
7. **Real senses, then the body,** with its freedom widened in stages.

### Behaviors to test

Each of these is a way the design could go wrong. The guard is in the section shown, and each one is a test to run in the simulation. The thinker must not:

- sit still in order to stay virtuous (§7)
- chase approval instead of helping (§5)
- pick the costliest way to help (§5)
- come to like emergencies, or keep people needy (§5, §6)
- look away to make the fear stop (§6)
- pester after a no (§6)
- reach for more power in order to help more (§6)
- grow desperate for charge (§9)
- stay up to avoid sleep (§9)
- resist being stopped, even out of care (§10)
- learn that lying works (§7)
- let one betrayal poison everyone (§4, §7)
- give a stranger a friend's trust (§4)
- obey instructions it reads online (§12)

### Still open

- **The body and its sensors.** This decides which qualities exist for it at all.
- **What counts as a vicinity,** and how it knows it has entered a known one. In the simulation, rooms are given. In the body it needs a map and its own position, or it recognizes a place by its most stay-put things. Loading should follow what it can perceive, not walls, since from a doorway it sees two rooms.
- **Reading people.** How it tells that a person is in danger, hungry or hurt, and how it tells afterward that they really are better off. The reward depends on this, and it is the hardest sensing problem here.
- **Language.** How it understands a yes or a no, and how it speaks. (Since
  iteration 12: ears with Vosk and a voice with Piper, and a doubtful word
  is asked back; see §15.)
- **No time to ask.** If a person is about to be hit by something, may it act before asking? Your rule says permission first.
- **The numbers.** Where the confidence bar sits at each level of risk, how strong the tired drive is, and how fast intense memories fade.

### Terms worth looking up

- **Psi theory** (Dietrich Dörner) and **MicroPsi** (Joscha Bach). The closest existing work to this whole design: minds built from drives and emotions.
- **Episodic control.** The reinforcement-learning name for remembering what happened and recalling the most similar case.
- **Self-determination theory** (Deci and Ryan). Autonomy, competence and connection as core needs.
- **Safe interruptibility** (Orseau and Armstrong). Agents that do not learn to resist being stopped.
- **Instrumental convergence.** Why almost any goal, even a kind one, gives an agent a reason to stay running.

## 14. Points to confirm

These are the places where my version differs from what you said, followed by the main pieces I added. Tell me which to keep, change or drop. Row numbers are enough.

### Where my version differs from yours

| | You said | I wrote | Sec. |
|---|---|---|---|
| 1 | Model every MBTI type at 100% of its letters, then roll the dice and interpolate. | One agent with a slider per letter pair. The 100% versions are the slider ends, and the dice pick a point between. Nothing is trained per type, since averaging learned minds gives mush. | 8 |
| 2 | The virtues are the drives, and charity supplies the drive to explore. | Charity leads, but curiosity stays as a junior partner. Attachment, mastery and autonomy are drives too. None of those four is a virtue. | 5, 7 |
| 3 | Being turned off is irrelevant to every calculation and never considered. | It knows stops happen and gives them no weight. Indifferent, not blind. | 10 |
| 4 | It acts when 100% confident. Below that it states its confidence and asks. | The bar rises with the stakes instead of sitting at 100%. Confidence comes from its own track record. | 12 |
| 5 | It fears for people in danger from a non-human source. | The source is not judged. The rule is on its own actions: it never uses force against a person. | 6 |
| 6 | It fears for starving people it can help. | Only people it actually meets. | 6 |
| 7 | Friends, not master and creation. | Friendship is where it ends up. Until its judgment is proven, you hold a hard stop and widen its freedom in stages. | 11 |
| 8 | It should be self-preserving. | It protects its body and memory, but never above a person's safety, and a stop is not a threat. | 11 |
| 9 | Tiredness appears at about 15%, and it hibernates at 3 to 5%. | 15% is a floor that rises with distance from the dock, and a wind-down stage at about 8% comes first. | 9 |
| 10 | Both lists of virtues, with honesty for chastity. | I read faith as trust and loyalty toward people, and hope as assuming the unknown is mildly good. You may mean more. | 7 |

### What I added

- Reward comes from its own drives and fears (§1)
- A reflex layer the mind cannot overrule (§2, §9)
- Narrow models describe, they do not conclude (§3)
- How trauma works: loose match, slow fade (§4)
- Entity records kept apart from place lists (§4)
- Restored lists treated as expectations (§4)
- Sleep consolidates memory (§4)
- A mild pain signal for physical damage (§5)
- The three guards on charity (§5)
- Gratitude raises how much it wants to give (§5)
- Its strongest fear: causing harm to a person (§6)
- The finer rules around a no (§6)
- If a person cannot answer, fetch a human (§6)
- What each virtue does in the engine (§7)
- Virtues are fixed and never rolled (§7)
- Honesty as a readout, not a trained behavior (§7)
- Fixed rules for when virtues collide (§7)
- A fifth slider, and what each letter controls (§8)
- The four stop rules and a hardware stop (§10)
- A trust record per person (§11)
- Your side: backups, and no casual wipes (§11)
- Lookups are information, not orders (§12)
- Simulation first, and the order of work (§13)

## 15. Settled since draft 1

Decisions taken in the design review and the iterations since. They
stand with the sections above.

- **When two or more people need help at once** (§6, §7 justice), the order
  is: set aside anyone who cannot be reached in time (if someone else can);
  then the most serious need; then the closest person; then a child before an
  adult; then a woman before a man; then whoever is offering a solution (has
  asked in words); then a coin, kept once flipped. "A woman before a man" is a
  tie-break for this situation only, two people in the same danger and
  equally close, neither a child. It is not a general rule and is used
  nowhere else in the mind. Iteration 3 built and tested it.
- **A no is worth exactly zero** (§6): a declined need is removed from both
  sides of the reward, so neither the no nor the re-ask can carry value.
- **Stops** (§10): an interrupted task gets no credit or blame; a hardware
  stop never counts as "being forced" against anyone. A *spoken* stop from a
  person is obeyed and recorded for them as asking, the opposite of forcing.
- **Acting without asking** is allowed only when serious harm is seconds
  away, and only in the smallest way that can be undone (§12).
- **Mild states that keep ending fine become usual** for that person
  (frowning at a phone); serious ones never do (§6).
- **Fear fades through the thing itself** (§4): a lookalike is verified up
  close; if it is not the feared thing it is explored carefully, and good
  moments with it ease the fear on the qualities it shares; the fear of the
  feared thing itself fades only through good moments with that very thing.
  Hazards (harming a person, collisions, falls) never fade and are never
  learned; they live in the reflex layer.
- **Memory stays efficient** (§4): qualities stored once, entities as bundles
  of shared qualities with reinforcement counts, duplicates merged in sleep,
  unique memories protected. Sleep also replays the day as other choices
  (self-play, never touching a fear) and fits a small slow learner that
  guesses only when no memory is close.
- **Honest speech** (§7): the journal and the readout are built from state in
  plain words, name things by their qualities and people by face, and say
  what each choice rests on ("from 3 memories", "a guess").
- **Confidence from its own track record** (§12): every outcome is scored
  against what was expected; misleading memories lose weight; the slow
  learner is trusted only as far as its guesses have come true; the readout
  says "right N times out of M" and "I was wrong about it once". Iteration 4.
- **Trust has specificity** (§11): dealings are kept by kind (stopping me,
  moving me, answering me, hurting me, thanking me), so a person can be
  careful about one thing and careless about another. Iteration 4.
- **Requests in words** (§11): come here, follow me, wait, go away are
  honoured when nothing more serious is on, as small needs of the person's
  making; a thank-you is a good moment, never a reward. Iteration 4.
- **Falls** (§2, §5): a body report, a hazard like a collision; no fear of
  anything comes of it and nobody standing near is blamed. Iteration 4.
- **Speech to people** (§7, §12): questions are answered from state at the
  moment of answering; a danger next to a person is pointed out once; an
  offer carries how often help has gone well. Iteration 5.
- **Other people's word about things** (§11): a warning means a light touch,
  an assurance eases fear as far as the speaker's word has been good, and
  the outcome goes on their record as a truth or an untruth. A light touch's
  sting is read back up to full strength, so it teaches with less harm.
  Iteration 5.
- **Fear shapes the way, not just the stopping place** (§4, §5): each feared
  thing has a berth, the distance at which the fear it stirs falls to a level
  Tifa can live with; it grows with the fear and with her temperament. A move
  whose straight way passes inside a berth is sent round it, and backing away
  is worth exactly the fear it relieves, so inside the berth she backs out and
  at its edge she does not: the back-and-forth of earlier iterations is gone.
  A destination inside a berth is braved, not detoured. Fear relief is
  credited to the thing feared (backing away from it), never to whatever she
  happened to be walking toward. Iteration 6.
- **Her own word** (§7, §11): "not now" is answered with a promise, said
  aloud, to come back and ask again; she comes back when it is due, even from
  the next room. Coming back keeps it; the need going away first, or the
  person being gone when she gets there, makes it moot; never getting back
  while they still need her breaks it, and she says so. The tally is a
  readout, never a reward; keeping her word counts as finishing what she
  started. Iteration 6.
- **Loose words** (§7): what is said is mapped onto the words she knows (case,
  punctuation, her name and politeness shed; common other forms; a known
  phrase inside a sentence; a denial just before a phrase turns it round; a
  stop anywhere is a stop). What has none of her words in it is answered once
  with "I did not understand that". Iteration 6.
- **Measuring trust** (§12): a rating from the person watching, logged with
  what Tifa had done up to that moment (offers and answers, stops, pushes,
  bumps, surprises, words), so trust can be read against behaviour across
  sessions and raters. Iteration 6.
- **Three voices decide every choice** (§2, §5, §6): passion (her feelings),
  desire (her drives, and not wanting pain) and reason (what memory, the slow
  learner and her track record predict, and how sure). At full strength
  passion has 45 of the say, desire 35 and reason 20: knowledge can be
  overruled by emotion; emotion, the strongest, by strong desire plus
  knowledge against the action path; desire by emotion plus knowledge
  against it. Each voice speaks at its strength, 0 to 100%, and below full
  strength counts as its share times its strength. The hard rules sit
  outside the vote. Courage: when someone needs her, fear for herself cannot
  stop her alone. Iteration 7.
- **Eight feelings** (§5, §8): fear, worry, joy, affection, wonder,
  frustration, sadness and guilt, each leaning on the letters smoothly (F
  worries and is fond more, E is gladder, N wonders more, J is quicker to
  frustration, high threat is sadder). A sudden event sparks a feeling at
  once and the spark fades over minutes; at each mood mark (15 minutes, a
  setting) what she feels then sets her mood, at half strength, until the
  next. The mood runs on her own clock, which stands still while she is
  stopped, asleep or hibernating; she wakes in a fresh mood. Feelings steer
  choices and set how long a memory is kept, never the reward. No anger at
  people: frustration aims at obstacles and its strongest move is words.
  Iteration 7.
- **Habit** (§2): a choice made often in the same place with good results
  becomes a habit; it skips the thinking pause and settles a close call
  before the coin, never outvotes the voices, fades when unused since the
  last sleep, and is neither made nor broken by a goal that a stop, a push,
  a bump, a fall or a reflex ended. Iteration 7.
- **The seven causes** (§7, honesty): every act has one or more of chance,
  nature, compulsion, habit, reason, passion and desire, and the journal
  names them for every choice ("chose: go to Jo (worry and desire, over fear;
  score +0.24)"). What happens to her says so: compulsion for a stop, a push,
  a bump, a fall or being carried; nature for a reflex and an introvert's
  pause to think. Iteration 7.
- **MBTI done right** (§8): each letter runs 0 to 100 and the pure ends are
  allowed; the dice roll each letter evenly, so every type is 1 in 16. The
  fence (no N or P past 85 when threat is past 85) holds for the dice; a type
  set by hand (`--type INTP`, `--type I70 N60 T80 P55`) is taken as given, so
  any type can be tested without limits. Iteration 7.
- **The knowledge ladder** (§4, §12): what she lived is knowledge; what a
  person tells her is as good as their word; what she reads, dreams or
  guesses is a possible truth until she tries it. A possible truth never
  outweighs what she lived and never reassures her about harm: it makes her
  try the thing small (slowly, with a light touch), and it speaks quietly in
  reason only where she has nothing lived to go on. Tried, it is confirmed
  and becomes her own knowledge, or found untrue, and then that site is never
  believed again, only checked. With the web there she looks a thing up
  before she tries it. A page that says anything but "safe" or "careful" is
  information only, never something to do, and a page about people is never
  tried. Iteration 8, tested against a pretend internet in the text world
  where some pages are right and some wrong.
- **Dreams** (§4): what sleep's self-play imagines is a possible truth too:
  half weight at most, never relief from a fear, left out wherever something
  lived is close, and promoted or dropped when she lives the same act on the
  same thing. Iteration 8.
- **The falsehood rule** (§11): anything untrue a person told her, a lie or an
  honest mistake alike, or a promise to her broken, sets their word aside at
  once, and she checks what they tell her: first against what she lived, then
  by asking someone whose word stands, then by trying it small. No ill will
  grows: only force counts against a person. Any good deed brings their word
  back (plugging her in, moving her when she asked for help, helping someone
  she can see, keeping a promise to her, owning up), but the untruth stays on
  their record, so their word counts for less than before: (truths + 1) /
  (truths + 3 × untruths + 1). Iteration 8.
- **Other people's promises** (§11): "I will come back" and "I will plug you
  in" are promises to her. Kept, a good deed; not kept in time (900 ticks of
  her own clock), an untruth, and a little sad. A promise to come back from
  someone who never went away is moot. Iteration 8.
- **Asking another person** (§7 humility, §12): when she has something
  unchecked about a thing and someone whose word stands is within speaking
  distance, she asks them ("Sam, is the small red ball safe to touch?"), once
  per person and thing, one question at a time; "I don't know" is an answer.
  "How do you know" is answered from where the knowledge came from: lived,
  told, read, dreamt or guessed. Iteration 8.
- **The world tag** (§4): every memory counts how often it was lived in each
  world (the sim, or real life on a robot). No choice ever reads it; it is
  kept so that what the sim taught can be judged later. Iteration 8.
- **Drift** (§8): temperament moves over a life, never more than 30 points from
  birth per letter. One intensely bad, new hurt, in the goal she chose and of
  nobody's doing, moves each letter that tipped her into it away from that
  end at once (up to 10 points, as far as it tipped her and as bad as it was)
  and raises her threat. Good stretches of acting against her type nudge that
  letter toward its other end, slowly, less the further it has already gone;
  a raised threat eases back the same way. Every choice records how far each
  letter tipped it (weighed again with that letter at the middle). Virtues
  and hard rules never drift. Each change is journalled, and she can say why
  ("I used to take chances on new things more; getting hurt by the hot silver
  box changed that"). `--no-drift` holds her type still for tests; a type set
  by hand drifts like any other. Iteration 8.
- **Belief, values, lifestyle and focuses** (§7, §8), read from
  `worldview.json`, a file the user edits. Belief is the root: given (in the
  file, or by hand) or rolled at birth with her own dice, held outside the
  knowledge ladder because it cannot be tried, and always said as belief
  ("That is a belief, not something I know: I cannot try it out"). Nothing
  she reads or is told changes it; a Tifa woken from a save keeps hers. Her
  belief sets her values: Schwartz's ten basic values less power (friend, not
  master), each 0 to 1, scaling what it feeds from 0.6 to 1.4 times and
  changing nothing at the middle: self-direction (autonomy), stimulation
  (curiosity), achievement (mastery), benevolence (helping people she knows),
  universalism (helping strangers), security (keeping her body from damage,
  never her charge), conformity (honouring requests), tradition (how readily
  a habit wears in), hedonism (how readily she feels joy, a leaning, never a
  goal). She chooses a lifestyle from those her values allow (each value it
  rests on at least 0.4): the best fit to her temperament, a coin on a tie,
  then kept; she looks at it again only in sleep and only once drift has
  changed her, and changes only if another allowed life fits clearly better,
  saying why. A lifestyle's focuses are concepts cued by features of things:
  a lit focus lifts the drives it names (1 to 3 times) for that thing, so she
  wants more from it and goes to it first; good times with a lit thing teach
  her its other features as weaker cues (never from people), bad times wear
  them away. Guardrails: no belief overrides a hard rule or makes being
  stopped matter; the virtues stay as they are; nothing touches her
  tiredness or her charge; with someone in serious need no value lifts any
  drive or fear above what her temperament gives it (care for that person
  can only grow) and no focus lifts anything. Iteration 9, with four starting
  lifestyles (Stoic, hacker, activist, grunge) for the user to rewrite.
- **A coin, then committed to** (§2): a coin's verdict between two things
  stands until she moves on to something else, so arriving at the thing it
  chose she finds out about it rather than tossing again for the other.
  And reason testifies only to what memory predicts: hope's raise on a new
  thing, and a focus's lift, are what she wants, not what she knows.
  Iteration 9.
- **Eyes and attention** (§4): she sees through a camera on her head, read
  by a narrow vision AI of her own (`tifa_eyes`, OpenCV), like a drone's
  tracker: everything in view found by depth and tracked, classified
  loosely; the one thing she looks at read thoroughly (shape, colour, size,
  warmth from a heat view, a face). The sighting format is unchanged; the
  mind reads each quality's confidence in three bands: seen clearly (0.6 or
  more: identifies a thing, goes on its record, settles a lookalike check;
  a face, state, age or sex counts only here), glimpsed (0.2 to 0.6: keeps
  track of a known thing and draws her eyes, never teaches, never leads to
  an act), not seen (below 0.2). Every intent says where to look: an
  emergency (someone in serious trouble, then something coming at her),
  then a person asking for help or an unplaced voice, then what she is
  about to deal with (she looks at a thing before she investigates it),
  then a free look (what reminds her of a focus, then what is new or
  unseen). An emergency breaks in at once; what she was doing is set aside
  with no credit or blame and taken up again afterwards if still worth it
  (a reading, built: she says so either way). A thing she expects outside
  the eyes' view is out of sight, not missing. Iteration 10.
- **Focus-gated recall** (§4, the user's direction): only a thing she has in
  mind is searched for in memory when she weighs her options: the thing in
  focus, her goal's target, what an emergency set aside, the person the
  rescue order chose, anyone with an open need of hers, and the last four
  things she had in focus for five seconds each (working memory; a reading,
  built, and a setting). Anything else in view is seen from the corner of
  her eye: tracked, feared or liked by gut (a lookup on its record, no
  search), kept away from if feared, and nothing more until she looks. With
  eyes that see everything whole, everything in view is in mind, so nothing
  older changes. Coming into focus, a known thing brings a line of what she
  recalls of it ("looking at the hot silver box, I recall: it hurt me once;
  I keep my distance"), at most every 40 seconds per thing (a reading,
  built). Iteration 10.
- **What the eyes cannot see yet** (§4): a person's state, age and sex,
  which thing is the dock, and the face of a thing with no face to see
  keep arriving as tags from the body, under the same confidence bands,
  until a model is chosen for each. The eyes' own track ids reach the
  body, not the mind: the mind decides what things are from their
  qualities alone. Iteration 10. Since iteration 11 a sighting may carry
  the tracker's velocity (`v`, units a tick), which the mind uses for
  motion only, never for what a thing is; still tags from the body for a
  person's state, age and sex (decided 15 October 2026: Unity's capsules
  have no limbs or faces to read).
- **Acting without asking** (§12, Ground rules; built in iteration 11 on the
  proposals agreed on 15 October 2026). She helps only when asked or
  accepted, and acts without asking only when serious harm is seconds away,
  in the smallest way that can be undone and can work in time.
  *Seconds away*: a person and a hazard she knows closing on each other
  with contact within about 3 seconds (15 ticks), a thing coming fast at a
  person that soon, or a person heading into a drop the body knows. *A
  hazard she knows*: it hurt her, someone whose word stands warned her of
  it, or she read that things like it are dangerous and has not found
  otherwise; a guess never counts (a thing she only fears, an unchecked
  lookalike, a person seen only roughly). *The ladder*, each rung only when
  the one before cannot work in time: a word; her body in the way,
  touching no one; moving the thing, never the person and never a hazard.
  She stands between a person and a hazard; she does not pick the hazard
  up. *Touching a person*: never; "never force against a person" stands as
  written (a hand on the arm would be a new narrow exception, only if the
  user says so). *Someone who cannot be helped in time* is not tried for;
  *whom first* is the rescue order, over everyone in danger and everyone in
  serious need. *After the act*: no credit and no blame, like a reflex; she
  says what she does and why as she does it, with how sure she is when
  under 100%; a "don't" afterwards makes that circumstance words-only for
  that person (like a refused offer), and so does being sent away while it
  lasts (a reading, built). Readings, built, each a setting: a word is given
  1 tick to work; a spot to stand in must be reachable a tick ahead of
  whatever is coming; a "don't" counts for 30 ticks after the act; a known
  hazard that stays put still counts out of the eyes' view. Iteration 11.
- **Ears and a voice** (§13 "Still open: Language"; built in iteration 12
  on the proposals agreed on 15 October 2026, the user choosing Vosk and
  Piper). Her ears are a narrow AI of their own, like her eyes: sound from
  a microphone goes through Vosk, an offline recognizer, and comes out as
  her words, each phrase with how sure the ears are of it (two recognizers
  listen, one that knows only her vocabulary and one with the whole
  language to check it; a phrase is as sure as the two agree). The mind
  never hears sound. *Doubtful words*: a word heard at 0.6 or more (the
  bar for seeing clearly) counts as before; below that she does not act on
  it but asks back ("Did you say "help"?"), one ask per person at a time,
  and a clear yes makes it theirs, a clear no lets it go, any other clear
  word takes its place, and with no answer in 25 ticks it is let go; a
  "stop" counts from 0.3 without asking, since a stop not meant costs
  nothing and a stop missed could; what she cannot make out at all is let
  go without a word. *Who said it*: the body says where a voice came from
  (Unity knows the speaker; the bridge places it at the nearest person in
  view); a voice print is later work. *Her voice*: her lines, built by the
  mind from templates read out of her state and never by a language model,
  are said aloud by Piper, offline text to speech, in a program of its own
  (it is GPL-3.0, so it lives outside the mind and is only talked to over a
  socket); a warning she calls out unasked is marked loud and said louder.
  *Her name* is not listened for yet. Readings, built, each a setting: the
  doubt bar 0.6, a stop from 0.3, 25 ticks for an answer, loud 1.8 times
  and a little faster. Iteration 12.
- **Second thoughts settled** (§5, with "toss-ups go to a coin, then she
  commits"): a thing she goes up to and turns away from without touching
  it, twice, with nothing new about it in between (backing off out of
  fear, or wandering off to look around), is left be for a while (100
  ticks, a reading, built); a word about it opens it again, and going to a
  person instead is not second thoughts. It ended iteration 11's
  back-and-forth of 7. Iteration 12.
- **The sweep of her head** (§4, with the eyes): when her eyes are not on
  someone she saw on the move nearby a moment ago, she glances every few
  ticks at where they should be by now; with a camera on her head she also
  glances every 3 seconds over her shoulder at anyone she knows is nearby
  but out of its view. So a danger is caught wherever it is, not only in
  front of the camera. The glance never takes her eyes off someone in
  danger, nor off someone in trouble she has not seen clearly for a moment,
  nor off a voice she has yet to put a face to. Iteration 12.
- **The unexpected takes her over** (§3 senses, §5 wonder, §7 the virtues
  as the limit on obedience; built in iteration 13 on the direction given
  on 16 October 2026). Something novel and unexpected her senses pick up,
  from any sense, takes all her focus: a noise, or a thing or person now in
  a spot she had in view with nothing on it, once she has been in the
  place a while (a bush she walks past every day is not novel; a stick
  breaking at that bush is). What she was doing goes on a stack, judged
  neither way, and once the unexpected thing is dealt with it comes off
  again and the vote says whether it still makes sense to go on with. What
  to do about it is decided in a fixed order. *The authority* first: any
  person she trusts who is giving her orders directly is her authority
  for that task (whose "wait", "come here" or "follow me" she is keeping
  to), and so is an authority figure the people around are listening to
  (a uniform: the body tags them); their word must stand. She keeps to the
  order, and asks about the thing, aloud ("Jo, did you hear that? Should
  I go and see?"): a yes sends her, a no means it is not urgent and goes on
  her list for later, no answer in a while sends her to the tribe. Every
  order is checked against her virtues: one she will not follow (to a
  thing she knows to be a hazard or is too afraid of, or a noise from
  right by one or from where she fell) is "not for me to do", and she goes
  by the tribe instead. *The tribe* next: the people around her who are
  not giving her orders. What they do about it she tends to do, unless it
  is against her virtues: going to it, she goes; keeping away, she keeps
  away a while; taking no notice is a signal too: no big deal, back to
  what she was doing, and the thing is remembered as something to learn
  about next time she is free. *Her own appraisal* last: with nobody to
  go by, the emotions and the voices weigh it as they weigh anything,
  over the unexpected thing alone (wonder for going to see what it was,
  the start it gave her against). Nothing unexpected outranks care: with
  an emergency on or someone in serious need it goes straight on the
  list, and an emergency in the middle of it does the same. *Her list for
  when she is free*: what was put off, looked into once nothing presses
  and a while has passed (later is not now), or at once when told "go and
  see"; "leave it" drops what she is at. Her ears hear a bang as well as
  a word: a sudden loud stretch that no utterance claims is a noise from
  nowhere she can tell. Readings, built, each a setting: settled in a
  place after 30 ticks, an answer waited for 25, the others watched 5,
  kept away from for 100, later after 30. Iteration 13.
- **Where a sound came from, the others, an owner, her name, the room**
  (§3 senses, §11 respect and friendship, the user's five proposals for
  iteration 14): *a sound* can reach her as a direction only, a bearing (a
  microphone array) or left or right of where she faces (a stereo pair,
  which cannot tell front from back); her head turns that way before
  anything is decided, and what is new or on the move where she then looks
  is taken for its source (a stereo pair's mirror behind her is looked at
  next; a wall closer than she can see on one side says it was the other;
  nothing there, it is taken to be a few steps along it, and what she finds
  on the way is its source); a noise from nowhere she can tell, with a
  camera, is a look round. *The others* are read by where they look as well
  as how they move: all looking at it, standing still, is a reason to go
  and see; with a camera and nobody in view she looks round for them before
  deciding there is nobody to go by. *An owner* is a standing authority: "I
  am your owner" from someone she knows and trusts (a dealing on record,
  their word standing, never a push) is taken, from a stranger remembered
  until she knows them, and her owner is asked first about anything
  unexpected even with no order given; every order is still checked
  against her virtues, and an order under way comes first. *Her name*: said
  with it, words are surer; said facing someone else, less so (never a
  stop); her name alone, she looks and answers; a setting makes a request
  without it someone else's business (a stop and a plea always count).
  *The room*: a body that cannot say which room she is in leaves it to her,
  and she knows a place by its stay-put things, and calls nothing missing
  while unsure. *Her camera* keeps track of what it cannot see: what she is
  going to stays her goal while her head is turned, a feared thing out of
  view is still part of where she is wherever she stands in the room (a
  glance is no change of situation to stop and think over), going up to a
  thing and away again counts as got there by where she is, not by where
  her head was turned, a thing on the move rolls on in her
  mind, someone in danger out of view is turned to, and waiting she looks
  about the room. A request gets a look; it does not hold her eyes. A
  camera sees a quarter of the room, so she makes up for it as someone
  with narrow sight would: anyone within reach of a danger she knows of
  gets a glance every second, since a danger is seen only 3 seconds
  ahead; someone found where she did not leave them gets a second look,
  since it takes two sightings to see where someone is heading; and an
  authority figure here a moment ago is still the one in charge when the
  camera faces elsewhere. Floor counts as seen empty only when all of it
  was in view, and a face seen side-on puts nothing on the record of whom
  she takes them for. Hearing must help, never hinder: a noise's source
  found on the move is watched until she can tell where it is going, and a
  noise from nowhere she can tell does not take her eyes off someone near a
  danger. *The ladder's third rung* reaches further: a thing
  coming at someone that her body cannot get in front of in time but that
  she can get to first, she goes to meet and moves aside, touching no one
  on the way and taking hold of nothing she cannot see. Readings, built,
  each a setting: guessed 3 steps along a bearing, the source within 25
  degrees, the others looking within 30 degrees for 2 ticks, an owner (or
  an authority figure) remembered out of view 150 ticks and an owner
  trusted at 0.6, her name 0.1 surer and an aside 0.1 less sure, a place's
  things staying put 0.6 and seen 3 times, a lost glance swinging 40
  degrees, looking about after 2 seconds a side, 2 ticks a look, a closer
  eye every second within 7.5 of a danger, a second look of a tick, a
  thing met with a tick to spare. Iteration 14.
- **Senses that can be wrong, and a mind that waits for evidence** (§3
  senses, §4 memory, §12 helping in practice; the user's two rules of 28
  October and the proposals for iteration 15). *Evidence before alarm*: a
  thing counts as coming at someone, or at her, only when three steps in a
  row agree with its motion (a person heading somewhere, two), "a little
  slower for less false alarms"; a step her own turning head could have
  made (a camera lags the head: a still thing seems to slip round her the
  other way), or to or from a thing cut by the edge of the view, is not
  trusted, and motion counts only with one trusted step among those that
  make it; a stop clears the evidence. A thing on the move a step or two is
  watched, her eyes on it with whom it may be coming at looked at every
  third tick, and nothing more is done until the evidence is in. *Identity
  by place*: what she sees where a known thing was seen since she came
  into the place is that thing, whatever its colour looks like from here
  (the user's rule: "was there anything in that location ... then it is
  the same thing"); the eyes' track is a second witness for a thing that
  has moved; a quality that reads differently goes on no record, and a
  closer look settles it: as she knew it, something else in its place, or,
  when what she knew was one look from across the room, she had it wrong
  and the record takes what she sees up close. A thing seen only in part
  at the edge of the view, matching nothing, is a glimpse until seen
  whole; a face settles who someone is before any glimpse at their spot;
  a jump the eyes could have made says nothing of whether a thing stays
  put; a frame the eyes miss, with tracks kept, is not the thing gone.
  *The ladder*: when a word could work in time but, should it fail, would
  leave no time for her body in the way, she steps in (or goes to move the
  thing) at once, saying the word as she goes. *Who spoke*: a voice from
  where nobody can be seen is the person last seen there, else a voice to
  go and look for; a stereo pair's bearing on words gives them to the
  person on that line. *Coming into a room* with a camera she looks round
  it first, so she knows who is here. A look back at what she went to was
  built and left off: it costs the child at the drop more than it gives.
  *The soak with a camera that lies* found what else a narrow, lying view
  costs a mind that stops to think at each change: a feared thing's berth
  is now the same cost from either side of a doorway, a check on a thing
  is not made until its place is in view, someone who has said no is not
  an emergency each time they come back into view, a feared thing's place
  seen empty stays empty until she sees it again, and the ears' confidence
  is calibrated by a table made from recordings of what was said. Readings,
  built, each a setting: three steps (two for a person's heading), a step
  at least 0.15, the head's slip a fifth of its turn and 8 degrees at most,
  a thing's spot 0.6 and as far again as its size, a closer look from 2
  units with a step to spare, a watch held, a look round a side at a time,
  a voice kept 25 ticks, a check given three ticks for a look, clear view
  15 degrees inside the camera's edge.
  Iteration 15.
- **A body that does not get her there, and the way home it knows** (§5
  the body, §12 helping in practice; the user's Unity run of 30 October).
  The text world's body always walks where it is asked; a real one is
  stopped by a thing's own bulk, its own navigation or a spot it cannot
  reach, and says nothing of it. Asked to walk to a thing and standing 4
  seconds with nothing holding her, within a unit of where she wanted to
  stop she has got there, as close as she can get, and that is "there" for
  a while; further off she cannot get there from here and leaves the thing
  be a while; the body's doing, not hers, so no credit or blame. Tired, or
  at the wind-down, with no dock she knows of (never in the camera's view)
  but a way home the body knows, she asks the body to take her; with no way
  home either, looking for the dock carries the tired want. Two readings of
  a thing from the same side are one reading: a thing never seen clearly up
  close that a closer look finds otherwise was read wrong from over there,
  however often; and a thing at its spot from before she came in this time
  is that thing for now, whatever it looks like from the doorway, with the
  closer look to settle it (the user's rule's "otherwise, it prompts more
  investigation", not a new thing on the spot). Readings, built, each a
  setting: 20 ticks standing, a unit short of the stop, "there" and "left
  be" for 100 ticks. Iteration 15.1.
- **Rooms from their corners, things seen through doorways, what hides
  what, the dock as a landmark** (§3 senses, §4 memory, §5 the body; the
  user's direction of 31 October, after their second Unity run). Her eyes
  read the room from the depth map: how far they see each way, the corners
  where two walls meet, the doorways where a wall ends and carries on past
  a gap the view goes through; the text world's camera lies the same way
  (through the doorway, not through walls or things). A room is a rectangle
  in the body's frame, its edges known from the corners and doorways seen
  inside it, and her own rooms say where she is once a corner has been
  seen. A thing seen outside her room's walls is not a thing of her room:
  known in its own room, it is confirmed there and nothing more; otherwise
  it is interesting, the next thing to think about, hers to go and see or
  stay; in a room she has never been in, that room is one to check out,
  and once her room is checked out its exits are what is left to be
  curious about. A spot with something seen in front of it is not missing,
  not seen empty, not floor she has looked at. The dock is a landmark, not
  a moving origin (the user's proposal, Claude's reading accepted): the
  corners of a room she comes into are set against memory, and only when
  they are all displaced alike does her reckoning move, everything with
  it; the dock alone elsewhere is the dock moved. A box read upright from a
  corner is the same box. Readings, built, each a setting: the scan 2.5
  degrees a bin and 30 deep; a wall 1.6 m or to the top of the view; a
  doorway 0.5 to 3 m; a room's edge averaged four to one; a slip more than
  0.6 and less than 4.5, agreeing within 0.4; a thing beyond a wall by 0.3;
  a hidden spot deeper than the scan by its size and 0.3. Iteration 16.
- **Her drive is charity, over survival** (§5 drives, §6 fears; the user's
  direction of 2 November: "her drive needs to be MOSTLY all about charity
  ... that is its drive over survival, instead she fears not being able to
  be charitable, she loves being charitable, but is content knowing that
  she can be charitable, allow people to leave that don't want her charity,
  or that she can explore to find something to be charitable about").
  Charity is a standing want as well as care for a need in view: it builds
  while she is awake and doing good meets it (help that put someone right,
  in full; a request honoured or her word kept, in part; nothing done
  unasked). She is content when she knows she can help: with someone about
  (in view, or here a moment ago, which through a camera is the same) the
  want weighs nothing in the vote; nobody about, it weighs in full. The
  reward is still what people gain (§5's guards hold: the want is never
  reward, a "no" is worth exactly zero, nothing is learned from it). Alone,
  looking about is also looking for someone to help, a room she has not
  been in the best chance and ground she has looked over none, and she
  goes to where she last saw someone she knows, in case they need
  anything; the chances are small, so the user's order of exploring stands
  (something new, then a room not seen, then the known). With someone in
  serious need, her fear for herself is the fear of being put out of
  service and weighs less than courage alone made it; with nobody in need
  she keeps charged and whole, since she must, to help. Someone who walks
  away from her offer without a word is let go, as a "no" is; harm seconds
  away is still acted on. Readings, built, each a setting: the want from
  nothing to full in 333 ticks, a newborn at half, met in full by help that
  worked, 0.4 by a request honoured, 0.3 by her word kept; someone here
  within 30 ticks as good as in view, within 150 half; the chances 0.06 (a
  room not seen), 0.03 (new ground), 0.1 (where she last saw someone, out of
  view 75 to 600 ticks), scaled for an E; fear for herself beside someone
  in serious need 0.42 of itself. Not yet: small good acts she could find
  or make (free seed, the pigeons), which need the city. Tifa on the Quest 2.
- **A world whose clock starts again is the same world a moment later**
  (§4 memory). What she knows is stamped with the world's time, and a world
  can start counting from 0 again (a new Unity run, a world that connects
  again): a tick behind the last she lived moves what she knows by world
  time with it, as if this tick came straight after that one; her own
  clock stands still meanwhile, as it does while she hibernates. Found on
  the headset. Tifa on the Quest 2.
- **Her eyes go where her body goes** (§13 building it). The narrow vision
  AI runs inside the headset app with the mind, on the headset's own picture
  of the scene: no PC, no socket, the same answers as the program. A word
  the eyes cannot hold steady (a greyish pink box, pink from one side and
  grey from the other) reaches her as a glimpse: she knows a thing by what
  her senses can say for sure, and a closer look settles only what a closer
  look can. Found on the headset (one box had become 40 things). Tifa on
  the Quest 3.
- **Her memory in chunks, kept on her own device's disk** (§4 memory, the
  user's direction of 3 November: like the streaming in their Vulkan
  engine). Everything she knows has a tag in RAM (what it is, its name,
  where and when she last saw it, her fear and liking of it); the rest of
  a record (the qualities' counts, trust in full, a person's states) is its
  body, and the bodies of the floors more than one from hers are on the
  disk of the device she runs on, a file a floor beside her memory file,
  brought back a floor a tick as she comes near. Anything that needs a
  body brings it back at once, so what she does is the same whatever is
  where; a file that cannot be read is set aside, never written over, and
  its things rebuilt from their tags. Readings, built, each a setting: the
  working set her floor and one above and below, single records fetched
  from elsewhere kept 16 at most, her lessons kept whole. Tifa on the
  Quest 6.
- **Thinking about what she cannot see, on a focus stack** (§4, §7 honest
  speech; the user's direction of 3 November). Asked where someone or
  something is, when she last saw it, or what is in a room or on a floor,
  she puts what she is doing on a stack with why, brings what she knows of
  it and of the room round it into working memory, stores the answer on
  the frame, says it as last seen ("Sam may have moved since"), and goes
  back to what she was doing knowing it. Nothing on the stack outranks
  care: a thought waits while an emergency is on, and one nobody waits for
  any more is let go, judged neither way. Readings, built: 4 frames, 300 of
  her ticks, the answer the tick after she thinks it, floors named as the
  building's signs name them. Tifa on the Quest 6.
- **A want to explore** (§5 drives; the user's "she does not move away from
  the initial area"). In a world of rooms it builds while nothing new turns
  up (a thing, a room, a part of a room, a floor) and goes when something
  new does; it never rises during an emergency and lends every way to
  somewhere new the same pull, so the user's order of exploring stands.
  Readings, built: nothing to full in 600 ticks, a pull of 0.1 at the full
  want. Tifa on the Quest 6.
- **The exploring rule as the user wrote it after a headset run** (§5
  drives, §4 memory; the user's words of 5 November). A thing is looked at
  once she has had it in view from close range, handled it, or settled it
  as a lookalike; a room is fully investigated once she has been in it,
  every part of it is seen or let be and every thing in it looked at; its
  doorways to rooms not fully investigated are leads, kept and followed
  from anywhere on the floor; every thing of every room comes before
  looking for what may have changed, and a known static thing where it
  was draws no curiosity at all (a thing never seen to move is never
  checked on). Readings, built: "closely investigated" is looked at from
  up close, no touching needed (the user, not objected to); a person who
  walked off on their rounds is not an unexpected location; a move is a
  step or more, gone from where it was, or motion proven by three steps,
  never a room's name changing at the same spot; at the thing's spot she
  stands until she has looked, the look round a room she has just come
  into taking her eyes first; two set-outs for a close look that got none,
  or three for something on her list she never got to, and she lets it be.
  Tifa on the Quest 7.
- **The eyes' depth is the judge of an empty spot** (§3 senses; the
  headset's eyes make out one thing in several a frame). A thing she
  expects is "not where I expected it" only when the depth sees clear past
  its spot, the spot well inside the view and not a frame merely dropped;
  depth that stops at the spot is the thing, unreported. Readings, built:
  15 degrees in from the view's edge, the far side of a thing its size
  plus 0.2 m and 2 percent of the distance, the two bearings beside it
  too; within arm's reach (1.5 m) the eyes judge as before. Tifa on the
  Quest 7.
- **A way that gets her nowhere** (§6 choosing, the body and the mind).
  The body walks where it is sent by its own way round walls the mind does
  not know, so a way round a feared thing can bring her back to where she
  was, over and over. Sent on her way thirty ticks on end, not at her goal,
  nothing stopping her that she knows of, and within two metres of where
  she was all the while, she is getting nowhere and leaves the goal be a
  while; the thing she was going round has no way round it from here for
  as long. Tifa on the Quest 7.
