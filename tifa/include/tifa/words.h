// Words said to Tifa, loosely. People do not speak in the engine's exact
// phrases: they say "Tifa, could you come here please?" or "yeah" or "watch
// out!". This maps what was said onto the words Tifa knows, or onto nothing.
#pragma once

#include <string>
#include <vector>

namespace tifa {

// The phrases Tifa acts on, exactly as the mind matches them.
const std::vector<std::string>& known_words();
// Every phrase she knows (iteration 12), for the ears' grammar: the known
// phrases, the other ways of saying them, the ones that count only on their
// own, and the words that mean nothing on their own (her name among them).
// Lowercase, no apostrophes, no duplicates, in no particular order.
std::vector<std::string> all_phrases();

// Lower-cased, punctuation dropped, spaces collapsed, her own name and
// politeness trimmed off the ends: what is left of what was said.
std::string tidy_words(const std::string& heard);

// The known phrase that what was said comes down to, or "" if none does.
// Exact phrases first, then common ways of saying them, then a known phrase
// said inside a longer sentence.
std::string canonical_word(const std::string& heard);

// A place named to her (iteration 14): "this is the kitchen", "we are in the
// hall" gives "kitchen", "hall"; anything else gives "". The names she can
// be told are a fixed list (place_names()), so the ears can hear them.
std::string place_named(const std::string& heard);
std::vector<std::string> place_names();

// A thing named to her (Tifa on the Quest 16): "that is a chair", "this is
// a stove", "it is called a lamp" gives "chair", "stove", "lamp"; anything
// else gives "". The names she can be told are the kinds the pretend
// internet knows (kind_names() in web.h), so the ears can hear them, and so
// that what a person calls a thing and what she reads of it meet.
std::string thing_named(const std::string& heard);
// Whether she is asked what a thing is: "what is that", "what is this",
// "what do you call that".
bool asks_what_it_is(const std::string& heard);
// A question about the thing her eyes are on (Tifa on the Quest 19): what it
// is for (1: "what is it for"), what it does (2: "what does it do"),
// whether it is dangerous (3: "is it dangerous", "is it safe"), what it
// looks like (4: "what does it look like"); 0 for anything else.
int asks_of_thing(const std::string& heard);

// Someone's need, said to her (Quest 21, 23 November 2026; the user's item 1:
// "when someone needs something, she picks the thing that is for that and
// goes to it or leads them there", and "Reading, own words, learning": a few
// needs she knows by heart, thirsty: a drink, tired: a seat). `about` is what
// such a need is for in her own words: groups split by spaces, each one word
// start or several ways of it split by "|" ("wash|clean hand": washing or
// cleaning, and hands), to be found in what she read things are for; `kind`
// a kind named outright ("I need a chair", "is there a sink"); `words` the
// need as she says it ("for washing hands", "a chair"). Said after "I need
// to", "I want to", "where can I" (a doing), after "I need", "I want", "is
// there" (a thing), or on its own ("I am thirsty"). A phrase she knew before
// is never a need ("I need help" is a plea, as ever). Both empty: not a need.
struct NeedSaid {
  std::string about;
  std::string kind;
  std::string words;
  bool empty() const { return about.empty() && kind.empty(); }
};
NeedSaid need_said(const std::string& heard);
// Quest 29: the needs she knows, by their words ("for sitting on"), for a language model to choose among; and the
// need of those words (empty when there is none).
std::vector<std::string> need_words_all();
NeedSaid need_by_words(const std::string& words);
// q45c (15 December, after his q45 run): the needs she knows with a few of the ways each is said, from her table
// ("for sitting on": "sit", "sit down", "a seat"), for the understanding server's card; and a need's words by what it
// is for ("wash|clean hand": "for washing hands"; empty when it is none of hers).
struct NeedCue {
  std::string words;
  std::vector<std::string> says;
};
std::vector<NeedCue> need_cues_all();
std::string need_words_of(const std::string& about);
// How well a need's `about` fits what a page says things are for, 0 to 1:
// the share of its groups with a word of the page that starts with one of
// the group's ways ("sit|seat" and "sitting on": 1; "wash|clean hand" and
// "washing laundry": 0.5; and "drink" and "keeping food cold": 0).
float need_fit(const std::string& about, const std::string& use);
void set_need_words_strict(bool on);  // q45f: "handle" is not "hand" (on by default)
bool need_words_strict_on();

// A question about something she may not have in view (Tifa on the Quest 6,
// the user's direction of 3 November: thinking about something far away):
// where someone or something is, when she last saw them, what is in a room,
// what is on a floor. `subject` is what it is about, as said: a name ("jo"),
// a thing's words ("red ball"), a room ("kitchen", "room 3"); for a floor,
// "above", "below", or the floor as the building's signs count it ("1" is
// the ground floor, "2" the one above it, "0" the basement, "top" the top).
enum class FarKind { Nothing, Where, When, WhatIn, WhatOn };
struct FarQuestion {
  FarKind kind = FarKind::Nothing;
  std::string subject;
};
FarQuestion far_question(const std::string& heard);
// The people's names the ears listen for in such a question (a fixed list,
// as place_names() is for rooms).
const std::vector<std::string>& people_names();
// Whether a question's subject is a name (one word that is no thing's).
bool far_subject_is_name(const std::string& subject);

// Whether her name is in what was said (iteration 14): "Tifa, come here".
bool says_her_name(const std::string& heard);

// The words the ears' small model hears her name as (iteration 14): it has
// no word "tifa", so these stand for it in the ears' grammar and are written
// back as "tifa".
const std::vector<std::string>& name_forms();

}  // namespace tifa
