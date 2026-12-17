#include "tifa/words.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <utility>
#include "tifa/web.h"

namespace tifa {

namespace {

// Longer phrases come first, so that "not now" is found before "no" and
// "thank you" before "you".
const std::vector<std::string> kKnown = {
    "i am not your owner", "what do you believe", "what matters to you", "who is your owner", "i will plug you in", "i will come back",
    "how do you live", "what do you see", "i am your owner", "how do you know", "what happened", "are you sure", "how are you",
    "i was wrong", "where are we", "who am i",
    "come here", "follow me", "thank you", "go and see", "dont know", "not now", "leave it", "go away",
    "careful", "thanks", "safe", "help", "stop", "wait", "yes", "no",
};

// Other ways of saying a known phrase. Checked as whole phrases after the
// exact ones, longest first, then as words inside a longer sentence. "no
// thanks" must come before "thanks" is looked for inside it, so it is listed
// here and the list is searched before the substring pass.
const std::vector<std::pair<std::string, std::string>> kSynonyms = {
    {"no thank you", "no"},          {"no thanks", "no"},             {"nope", "no"},
    {"not right now", "not now"},    {"maybe later", "not now"},      {"later", "not now"},
    {"in a minute", "not now"},      {"not yet", "not now"},
    {"yes please", "yes"},           {"please do", "yes"},            {"go ahead", "yes"},
    {"yeah", "yes"},                 {"yep", "yes"},                  {"sure", "yes"},
    {"ok", "yes"},                   {"okay", "yes"},                 {"all right", "yes"},
    {"come over", "come here"},      {"come over here", "come here"}, {"over here", "come here"},
    {"come to me", "come here"},     {"come on", "come here"},
    {"follow", "follow me"},         {"come with me", "follow me"},   {"this way", "follow me"},
    {"hold on", "wait"},             {"hang on", "wait"},             {"hold still", "wait"},
    {"stay there", "wait"},          {"stay", "wait"},                {"one moment", "wait"},
    {"leave me alone", "go away"},   {"leave", "go away"},            {"get away", "go away"},
    {"back off", "go away"},         {"give me some room", "go away"},
    {"halt", "stop"},                {"freeze", "stop"},              {"enough", "stop"},
    {"that is enough", "stop"},      {"thats enough", "stop"},
    {"thank you very much", "thank you"}, {"cheers", "thank you"},    {"ta", "thank you"},
    {"help me", "help"},             {"i need help", "help"},         {"can you help", "help"},
    {"how are you doing", "how are you"}, {"how do you feel", "how are you"},
    {"are you ok", "how are you"},   {"are you okay", "how are you"}, {"you ok", "how are you"},
    {"what can you see", "what do you see"}, {"what is there", "what do you see"},
    {"what do you know", "what do you see"},
    {"what is wrong", "what happened"}, {"whats wrong", "what happened"}, {"what is the matter", "what happened"},
    {"what went wrong", "what happened"}, {"tell me what happened", "what happened"},
    {"do you know me", "who am i"},  {"do you know who i am", "who am i"}, {"who am i to you", "who am i"},
    {"you sure", "are you sure"},    {"really", "are you sure"},      {"are you certain", "are you sure"},
    {"watch out", "careful"},        {"be careful", "careful"},       {"look out", "careful"},
    {"dangerous", "careful"},        {"danger", "careful"},           {"hot", "careful"},
    {"that is hot", "careful"},      {"thats hot", "careful"},        {"do not touch", "careful"},
    {"dont touch", "careful"},
    {"it is safe", "safe"},          {"its safe", "safe"},            {"it is fine", "safe"},
    {"its fine", "safe"},            {"harmless", "safe"},            {"not hot", "safe"},
    {"it is cold", "safe"},          {"its cold", "safe"},            {"you can touch it", "safe"},
    // Iteration 8: people's own promises to her, owning up, not knowing, and
    // asking where she got something from.
    {"i will be back", "i will come back"},       {"ill be back", "i will come back"},
    {"ill come back", "i will come back"},        {"i will be right back", "i will come back"},
    {"ill be right back", "i will come back"},    {"be right back", "i will come back"},
    {"back soon", "i will come back"},            {"brb", "i will come back"},
    {"i will charge you", "i will plug you in"},  {"ill plug you in", "i will plug you in"},
    {"ill charge you", "i will plug you in"},     {"let me plug you in", "i will plug you in"},
    {"i will put you on the dock", "i will plug you in"}, {"ill put you on the dock", "i will plug you in"},
    {"my mistake", "i was wrong"},                {"my bad", "i was wrong"},
    {"i made a mistake", "i was wrong"},          {"i got it wrong", "i was wrong"},
    {"i was mistaken", "i was wrong"},            {"that was wrong of me", "i was wrong"},
    {"i lied", "i was wrong"},                    {"i told you wrong", "i was wrong"},
    {"i dont know", "dont know"},                 {"no idea", "dont know"},
    {"i have no idea", "dont know"},              {"not sure", "dont know"},
    {"i am not sure", "dont know"},               {"im not sure", "dont know"},
    {"beats me", "dont know"},                    {"dunno", "dont know"},
    {"how did you know", "how do you know"},      {"how do you know that", "how do you know"},
    {"where did you hear that", "how do you know"}, {"where did you learn that", "how do you know"},
    {"where did you read that", "how do you know"}, {"who told you", "how do you know"},
    // Iteration 9: her belief, her values and her lifestyle.
    {"what is your belief", "what do you believe"},   {"what are your beliefs", "what do you believe"},
    {"do you believe in god", "what do you believe"}, {"do you believe in anything", "what do you believe"},
    {"are you religious", "what do you believe"},     {"what is your religion", "what do you believe"},
    {"what do you value", "what matters to you"},     {"what are your values", "what matters to you"},
    {"what do you care about", "what matters to you"}, {"what is important to you", "what matters to you"},
    {"whats important to you", "what matters to you"},
    {"what is your lifestyle", "how do you live"},    {"whats your lifestyle", "how do you live"},
    {"what kind of life do you live", "how do you live"}, {"what are you into", "how do you live"},
    {"why do you live like that", "how do you live"},
    // Iteration 11: not wanting what she did unasked.
    {"dont do that", "no"},                       {"do not do that", "no"},
    {"i did not want that", "no"},                {"i didnt want that", "no"},
    {"i did not need that", "no"},                {"i didnt need that", "no"},
    // Iteration 13: an order about something unexpected: go and see what it
    // is, or leave it be.
    {"go and look", "go and see"},                {"go see", "go and see"},
    {"go look", "go and see"},                    {"have a look", "go and see"},
    {"take a look", "go and see"},                {"check it out", "go and see"},
    {"go check", "go and see"},                   {"go and check", "go and see"},
    {"see what it is", "go and see"},             {"go find out", "go and see"},
    {"find out what it is", "go and see"},
    {"never mind", "leave it"},                   {"ignore it", "leave it"},
    {"leave it alone", "leave it"},               {"let it be", "leave it"},
    {"forget it", "leave it"},                    {"it is nothing", "leave it"},
    {"its nothing", "leave it"},                  {"no big deal", "leave it"},
    {"dont worry about it", "leave it"},          {"do not worry about it", "leave it"},
    {"leave that", "leave it"},
    // Iteration 14: someone who says they are her owner (a standing
    // authority, taken from someone she trusts), the question who is, and
    // where she is.
    {"i am in charge of you", "i am your owner"}, {"im in charge of you", "i am your owner"},
    {"i am in charge", "i am your owner"},        {"im in charge", "i am your owner"},
    {"im your owner", "i am your owner"},         {"i am your boss", "i am your owner"},
    {"im your boss", "i am your owner"},          {"i am your manager", "i am your owner"},
    {"im your manager", "i am your owner"},       {"you answer to me", "i am your owner"},
    {"you work for me", "i am your owner"},       {"i am responsible for you", "i am your owner"},
    {"im not your owner", "i am not your owner"}, {"i am not in charge", "i am not your owner"},
    {"im not in charge", "i am not your owner"},  {"i am not your boss", "i am not your owner"},
    {"im not your boss", "i am not your owner"},  {"you do not answer to me", "i am not your owner"},
    {"you dont answer to me", "i am not your owner"},
    {"who is in charge", "who is your owner"},    {"whos in charge", "who is your owner"},
    {"who is your boss", "who is your owner"},    {"whos your owner", "who is your owner"},
    {"who do you answer to", "who is your owner"}, {"who owns you", "who is your owner"},
    {"where are you", "where are we"},            {"what room is this", "where are we"},
    {"what place is this", "where are we"},       {"where is this", "where are we"},
    {"do you know where you are", "where are we"},
};

// Ways of saying a known phrase that count only when they are all that was
// said: "here!" is a call, but "what is here" is not.
const std::vector<std::pair<std::string, std::string>> kExactOnly = {
    {"here", "come here"}, {"come", "come here"}, {"go", "go away"}, {"careful now", "careful"},
    {"dont", "no"},        {"do not", "no"},
};

// Words that carry no meaning of their own at the ends of a sentence.
const std::vector<std::string> kFiller = {"tifa", "hey", "hi", "hello", "please", "then", "oh", "um", "so", "well"};

std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == ' ') {
      if (!cur.empty()) out.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

std::string join(const std::vector<std::string>& words, size_t from, size_t to) {
  std::string out;
  for (size_t i = from; i < to; ++i) {
    if (!out.empty()) out += ' ';
    out += words[i];
  }
  return out;
}

bool is_filler(const std::string& w) {
  for (const auto& f : kFiller)
    if (w == f) return true;
  return false;
}

// Where `phrase` occurs in `words` as whole words, in order (-1 if nowhere).
int find_phrase(const std::vector<std::string>& words, const std::string& phrase) {
  const std::vector<std::string> p = split(phrase);
  if (p.empty() || p.size() > words.size()) return -1;
  for (size_t i = 0; i + p.size() <= words.size(); ++i) {
    bool all = true;
    for (size_t j = 0; j < p.size() && all; ++j) all = words[i + j] == p[j];
    if (all) return static_cast<int>(i);
  }
  return -1;
}

// A denial just before a phrase turns it round: "not safe" is a warning, "not
// sure" and "no help needed" are a no, and a denied request or stop is
// nothing she knows what to do with. "no" counts only right before the
// phrase ("no, please help" is still a plea); the others within two words.
const std::vector<std::string> kDenials = {"not", "dont", "never", "cant", "cannot", "wont", "isnt", "arent", "nothing", "neither", "nor"};

bool denied(const std::vector<std::string>& words, int at) {
  if (at >= 1 && words[static_cast<size_t>(at - 1)] == "no") return true;
  for (int back = 1; back <= 2 && at - back >= 0; ++back)
    for (const auto& d : kDenials)
      if (words[static_cast<size_t>(at - back)] == d) return true;
  return false;
}

std::string turned_round(const std::string& word) {
  if (word == "safe") return "careful";
  if (word == "yes" || word == "help") return "no";
  if (word == "not now" || word == "no" || word == "thank you" || word == "careful") return word;
  if (word == "how are you" || word == "what do you see" || word == "what happened" || word == "who am i" || word == "are you sure" ||
      word == "how do you know" || word == "what do you believe" || word == "what matters to you" || word == "how do you live" ||
      word == "who is your owner" || word == "where are we")
    return word;
  if (word == "i am your owner") return "i am not your owner";  // "I am not in charge of you"
  return "";  // a denied request, or a denied stop: nothing she can act on
}

// Places she can be told the name of (iteration 14), and the ways of
// telling her: "this is the kitchen", "we are in the hall".
const std::vector<std::string> kPlaceNames = {"living room", "dining room", "bedroom", "bathroom", "kitchen", "hallway", "hall",
                                              "office", "study", "garage", "garden", "yard", "porch", "workshop", "lab",
                                              "basement", "attic", "nursery", "playroom", "lounge", "den"};
const std::vector<std::string> kPlacePrefixes = {"this is the", "this is my", "this is our", "we are in the", "you are in the",
                                                 "this room is the", "welcome to the", "here is the"};

// Her name as the ears' small model can hear it (iteration 14): the model
// has no word "tifa", so these, the words it does have that sound most like
// it, stand for her name in the ears' grammar, and the ears write each as
// "tifa". Picked from what the whole-language model heard Piper's voice say
// "Tifa" as, and from the words it knows that are nearest it.
const std::vector<std::string> kNameForms = {"tiefer", "teva", "tivo", "shiva", "deepa", "fifa", "diva"};

// Questions about what she may not see (Quest 6): how they begin.
const std::vector<std::pair<std::string, FarKind>> kFarPrefixes = {
    {"when was the last time you saw", FarKind::When}, {"when did you last see", FarKind::When}, {"when did you see", FarKind::When},
    {"do you know where", FarKind::Where},             {"where did you last see", FarKind::Where}, {"where did you see", FarKind::Where},
    {"have you seen", FarKind::Where},                 {"where is", FarKind::Where},          {"wheres", FarKind::Where},
    {"where are", FarKind::Where},
    {"what is on", FarKind::WhatOn},                   {"whats on", FarKind::WhatOn},         {"who is on", FarKind::WhatOn},
    {"what is in", FarKind::WhatIn},                   {"whats in", FarKind::WhatIn},         {"who is in", FarKind::WhatIn},
    {"what is", FarKind::WhatOn},                      {"whats", FarKind::WhatOn},            {"who is", FarKind::WhatOn},
};
const std::vector<std::string> kPeopleNames = {"jo", "ann", "pat", "visitor", "max", "lee", "kim", "ray", "mia", "tom", "eve", "zoe", "ben", "ivy",
                                               "gus", "nia", "ada", "leo"};
const std::vector<std::string> kThingWords = {"ball", "box", "figure", "dock", "stairs", "vase", "bin", "chair", "table"};
const std::vector<std::string> kColourWords = {"red", "blue", "green", "yellow", "white", "black", "silver", "brown", "orange", "purple", "pink", "grey"};
const std::vector<std::pair<std::string, std::string>> kNumberWords = {
    {"one", "1"}, {"two", "2"}, {"three", "3"}, {"four", "4"}, {"five", "5"}, {"six", "6"}, {"seven", "7"}, {"eight", "8"}, {"nine", "9"}, {"ten", "10"},
    {"first", "1"}, {"second", "2"}, {"third", "3"}, {"fourth", "4"}, {"fifth", "5"}, {"sixth", "6"}};

std::string number_of(const std::string& w) {
  for (const auto& n : kNumberWords)
    if (w == n.first) return n.second;
  bool digits = !w.empty();
  for (char c : w) digits = digits && std::isdigit(static_cast<unsigned char>(c));
  return digits ? w : "";
}

// Quest 21 (23 November): the needs she knows by heart. Each: what it is for
// in her own words (need_fit's groups), how she says it, and the ways it is
// said: a doing (after "i need to", "i want to", "where can i"), a thing
// (after "i need", "i want", "is there") or on its own (a state). None of
// them holds a word or phrase she knew before (a test says so).
struct NeedEntry {
  const char* about;
  const char* words;
  std::vector<std::string> doing, thing, state;
};
const std::vector<NeedEntry>& need_table() {
  static const std::vector<NeedEntry> t = {
      {"sit|seat", "for sitting on", {"sit", "sit down", "have a seat", "take a seat"}, {"a seat", "somewhere to sit", "a place to sit"}, {}},
      {"sit|seat|rest|lying|lie|sleep", "for a rest", {"rest", "have a rest"}, {"a rest"}, {"i am tired", "im tired"}},
      {"lying|lie", "for lying on", {"lie down"}, {"somewhere to lie down"}, {}},
      {"sleep", "for sleeping", {"sleep", "have a nap", "take a nap"}, {"a nap", "somewhere to sleep"}, {}},
      {"wash|clean hand", "for washing hands", {"wash my hands", "wash up", "clean my hands"}, {}, {"my hands are dirty"}},
      {"read|book", "for reading", {"read", "read a book"}, {"a book", "something to read"}, {}},
      {"writ|work", "for working at", {"write", "work", "do some work"}, {"somewhere to work", "a place to work"}, {}},
      {"food|eat|snack", "for food", {"eat", "get something to eat", "have a snack"}, {"food", "something to eat", "a snack"}, {"i am hungry", "im hungry"}},
      {"drink", "for a drink", {"drink", "get a drink", "have a drink"}, {"a drink", "something to drink"}, {"i am thirsty", "im thirsty"}},
      {"cook|bak|roast", "for cooking", {"cook", "cook something"}, {}, {}},
      {"coffee", "for coffee", {"make coffee", "get a coffee", "have a coffee"}, {"a coffee", "coffee"}, {}},
      {"music|listen|news", "for music", {"listen to music", "listen to the news"}, {"music", "some music"}, {}},
      {"play|toy|game", "for playing", {"play", "play a game"}, {"something to play with", "a toy"}, {"i am bored", "im bored"}},
      {"exercis", "for exercise", {"exercise", "work out"}, {}, {}},
      {"rubbish|waste|trash|litter", "for rubbish", {"throw this away", "throw something away", "get rid of this", "throw away my rubbish"}, {"somewhere for rubbish"}, {}},
      {"placing|put", "for putting things on", {"put this down", "put something down", "put my things down"}, {}, {}},
      {"coat|hang", "for coats", {"hang my coat", "hang up my coat", "hang this up"}, {"somewhere for my coat"}, {}},
      {"post|letter|send", "for posting letters", {"post a letter", "post this", "send a letter"}, {}, {}},
      {"stor|keep|hold thing", "for keeping things in", {"put this away", "store this", "keep this"}, {"somewhere to put this"}, {}},
      {"heat|warm", "for warmth", {"warm up", "get warm"}, {}, {"i am cold", "im cold"}},
      {"light", "for light", {"see better", "turn on a light"}, {"a light", "some light"}, {"it is dark", "its dark", "it is too dark", "its too dark"}},
      {"flower", "for flowers", {"put these flowers somewhere", "put some flowers"}, {"something for flowers"}, {}},
      {"paper|file", "for papers", {"file these papers", "put these papers away"}, {"somewhere for papers"}, {}},
      {"paint", "for painting", {"paint", "do some painting"}, {}, {}},
  };
  return t;
}
// The ears hear the first three of each (all_phrases); the rest are other ways of saying it, typed or in the text world.
const std::vector<std::string> kNeedDoing = {"i need to",           "i want to",           "where can i",       "i would like to",           "id like to",
                                             "i need somewhere to", "is there somewhere to", "is there somewhere i can", "is there anywhere i can",
                                             "is there a place to", "can i",               "i have to"};
const std::vector<std::string> kNeedThing = {"i need", "i want", "is there", "i would like", "id like", "where can i get", "where can i find", "do you have",
                                             "i am looking for", "im looking for"};
const std::vector<std::string> kNeedKind = {"i need", "is there", "where can i find", "i want", "where can i get", "i am looking for", "im looking for", "i would like"};

}  // namespace

const std::vector<std::string>& people_names() { return kPeopleNames; }

bool far_subject_is_name(const std::string& subject) {
  if (subject.empty() || subject.find(' ') != std::string::npos) return false;
  for (const auto& t : kThingWords)
    if (subject == t || subject == t + "s" || subject == t + "es") return false;
  for (const auto& c : kColourWords)
    if (subject == c) return false;
  return true;
}

FarQuestion far_question(const std::string& heard) {
  FarQuestion q;
  std::vector<std::string> words = split(tidy_words(heard));
  while (words.size() > 1 && is_filler(words.front())) words.erase(words.begin());
  const std::string tidy = join(words, 0, words.size());
  for (const auto& pf : kFarPrefixes) {
    if (tidy.compare(0, pf.first.size(), pf.first) != 0 || tidy.size() <= pf.first.size() + 1 || tidy[pf.first.size()] != ' ') continue;
    std::vector<std::string> rest = split(tidy.substr(pf.first.size() + 1));
    // "do you know where jo is", "where is jo now": the ends say nothing.
    while (!rest.empty() && (rest.back() == "is" || rest.back() == "are" || rest.back() == "now" || rest.back() == "today" || rest.back() == "lately" ||
                             rest.back() == "last" || is_filler(rest.back())))
      rest.pop_back();
    while (!rest.empty() && (rest.front() == "the" || rest.front() == "a" || rest.front() == "an" || rest.front() == "my" || rest.front() == "our"))
      rest.erase(rest.begin());
    if (rest.empty()) return q;
    FarKind kind = pf.second;
    // A floor: "on floor 2", "on the floor above", "upstairs", "on the ground floor".
    if (kind == FarKind::WhatOn) {
      std::string f;
      if (rest[0] == "upstairs" || rest[0] == "above") f = "above";
      else if (rest[0] == "downstairs" || rest[0] == "below") f = "below";
      else if (rest.size() >= 2 && rest[0] == "floor" && (rest[1] == "above" || rest[1] == "up")) f = "above";
      else if (rest.size() >= 2 && rest[0] == "floor" && (rest[1] == "below" || rest[1] == "down")) f = "below";
      else if (rest.size() >= 2 && rest[0] == "floor") f = number_of(rest[1]);
      else if (rest.size() >= 2 && rest[1] == "floor") {
        if (rest[0] == "ground" || rest[0] == "lobby" || rest[0] == "bottom") f = "1";
        else if (rest[0] == "top") f = "top";
        else f = number_of(rest[0]);
      } else if (rest[0] == "lobby" || rest[0] == "ground") f = "1";
      else if (rest[0] == "basement") f = "0";
      else if (rest[0] == "roof") f = "top";
      if (f.empty()) return q;  // "what is that": not a floor
      q.kind = FarKind::WhatOn;
      q.subject = f;
      return q;
    }
    if (kind == FarKind::WhatIn) {
      // The basement is a floor (the building's); any other room is one
      // named to her, or by her own number ("room 3").
      if (rest.size() == 1 && rest[0] == "basement") {
        q.kind = FarKind::WhatOn;
        q.subject = "0";
        return q;
      }
      const std::string r = join(rest, 0, rest.size());
      for (const auto& name : kPlaceNames)
        if (r == name || r == name + " room") {
          q.kind = FarKind::WhatIn;
          q.subject = name;
          return q;
        }
      if (rest.size() == 2 && rest[0] == "room" && !number_of(rest[1]).empty()) {
        q.kind = FarKind::WhatIn;
        q.subject = "room " + number_of(rest[1]);
      }
      return q;
    }
    // Someone or something: a thing's words, or a name (one word that is no
    // thing's: whoever she knows by that face).
    const std::string who = join(rest, 0, rest.size());
    if (!far_subject_is_name(who)) {
      bool thing = false;
      for (const auto& w : rest) {
        for (const auto& t : kThingWords) thing = thing || w == t || w == t + "s" || w == t + "es";
        for (const auto& c : kColourWords) thing = thing || w == c;
      }
      if (!thing) return q;
    }
    for (const char* not_one : {"you", "we", "us", "me", "i", "this", "that", "it", "he", "she", "they", "him", "her", "them", "everyone", "everybody",
                                "someone", "somebody", "anyone", "anybody", "here", "there", "home"})
      if (who == not_one) return q;
    q.kind = kind;
    q.subject = who;
    return q;
  }
  return q;
}

const std::vector<std::string>& known_words() { return kKnown; }

std::vector<std::string> place_names() { return kPlaceNames; }

// Naming a thing to her (Quest 16), and asking her what a thing is.
const std::vector<std::string> kThingPrefixes = {"that is called", "this is called", "it is called", "we call that", "we call this", "we call it",
                                                 "that is",        "this is",        "it is",        "thats",        "its"};
const std::vector<std::string> kWhatIsIt = {"what is that", "what is this", "whats that", "whats this", "what is it", "what do you call that",
                                            "what do you call this", "what is that called", "what is this called", "what is that thing", "what is this thing"};

std::string thing_named(const std::string& heard) {
  std::vector<std::string> words = split(tidy_words(heard));
  while (words.size() > 1 && is_filler(words.front())) words.erase(words.begin());
  const std::string tidy = join(words, 0, words.size());
  for (const auto& prefix : kThingPrefixes) {
    if (tidy.compare(0, prefix.size(), prefix) != 0 || tidy.size() <= prefix.size() + 1 || tidy[prefix.size()] != ' ') continue;
    std::string rest = tidy.substr(prefix.size() + 1);
    for (const std::string article : {"a ", "an ", "the "})
      if (rest.compare(0, article.size(), article) == 0) {
        rest = rest.substr(article.size());
        break;
      }
    for (const auto& name : kind_names())
      if (rest == name) return name;
  }
  return "";
}

bool asks_what_it_is(const std::string& heard) {
  std::vector<std::string> words = split(tidy_words(heard));
  while (words.size() > 1 && is_filler(words.front())) words.erase(words.begin());
  const std::string tidy = join(words, 0, words.size());
  for (const auto& q : kWhatIsIt)
    if (tidy == q) return true;
  return false;
}
// Quest 19: what a person asks of the thing her eyes are on.
const std::vector<std::string> kWhatFor = {"what is it for",      "what is that for",      "what is this for",       "whats it for",          "whats that for",
                                           "what is it used for", "what is that used for", "what do you use it for", "what do you use that for"};
const std::vector<std::string> kWhatDoes = {"what does it do", "what does that do", "what does this do", "what happens if you push it", "what happens when you push it"};
const std::vector<std::string> kDangerous = {"is it dangerous", "is that dangerous",    "is this dangerous", "is it safe",       "is that safe",
                                             "is this safe",    "is it safe to touch",  "is that safe to touch", "can it hurt me", "does it hurt"};
const std::vector<std::string> kLooksLike = {"what does it look like", "what does that look like", "what does this look like", "describe it", "describe that"};

int asks_of_thing(const std::string& heard) {
  std::vector<std::string> words = split(tidy_words(heard));
  while (words.size() > 1 && is_filler(words.front())) words.erase(words.begin());
  const std::string tidy = join(words, 0, words.size());
  for (const auto& q : kWhatFor)
    if (tidy == q) return 1;
  for (const auto& q : kWhatDoes)
    if (tidy == q) return 2;
  for (const auto& q : kDangerous)
    if (tidy == q) return 3;
  for (const auto& q : kLooksLike)
    if (tidy == q) return 4;
  return 0;
}

std::vector<std::string> need_words_all() {
  std::vector<std::string> out;
  for (const auto& e : need_table())
    if (std::find(out.begin(), out.end(), e.words) == out.end()) out.push_back(e.words);
  return out;
}

std::vector<NeedCue> need_cues_all() {
  std::vector<NeedCue> out;
  for (const auto& e : need_table()) {
    if (std::any_of(out.begin(), out.end(), [&e](const NeedCue& c) { return c.words == e.words; })) continue;
    NeedCue c;
    c.words = e.words;
    for (size_t i = 0; i < e.doing.size() && i < 2; ++i) c.says.push_back(e.doing[i]);
    if (!e.thing.empty()) c.says.push_back(e.thing[0]);
    if (!e.state.empty()) c.says.push_back(e.state[0]);
    out.push_back(c);
  }
  return out;
}

std::string need_words_of(const std::string& about) {
  for (const auto& e : need_table())
    if (about == e.about) return e.words;
  return std::string();
}

NeedSaid need_by_words(const std::string& words) {
  NeedSaid out;
  for (const auto& e : need_table())
    if (words == e.words) {
      out.about = e.about;
      out.words = e.words;
      break;
    }
  return out;
}

NeedSaid need_said(const std::string& heard) {
  NeedSaid out;
  std::vector<std::string> words = split(tidy_words(heard));
  while (words.size() > 1 && is_filler(words.front())) words.erase(words.begin());
  // What says nothing at the end: "can I sit somewhere", "is there a bin around here".
  while (words.size() > 2 && (words.back() == "somewhere" || words.back() == "here" || words.back() == "now" || words.back() == "nearby" ||
                              words.back() == "please" || (words.back() == "around" && words.size() > 3)))
    words.pop_back();
  if (words.size() > 3 && words[words.size() - 2] == "around" && words.back() == "here") words.resize(words.size() - 2);
  const std::string tidy = join(words, 0, words.size());
  if (tidy.empty()) return out;
  // A phrase she knew before is that, never a need ("i need help").
  for (const auto& k : kKnown)
    if (tidy == k) return out;
  for (const auto& s : kSynonyms)
    if (tidy == s.first) return out;
  for (const auto& s : kExactOnly)
    if (tidy == s.first) return out;
  auto rest_after = [&](const std::string& prefix, std::string& rest) {
    if (tidy.size() <= prefix.size() + 1 || tidy.compare(0, prefix.size(), prefix) != 0 || tidy[prefix.size()] != ' ') return false;
    rest = tidy.substr(prefix.size() + 1);
    return true;
  };
  auto from = [&](const NeedEntry& e) {
    out.about = e.about;
    out.words = e.words;
    return out;
  };
  for (const auto& e : need_table())
    for (const auto& s : e.state)
      if (tidy == s) return from(e);
  for (const auto& p : kNeedDoing) {
    std::string rest;
    if (!rest_after(p, rest)) continue;
    for (const auto& e : need_table())
      for (const auto& d : e.doing)
        if (rest == d) return from(e);
  }
  for (const auto& p : kNeedThing) {
    std::string rest;
    if (!rest_after(p, rest)) continue;
    for (const auto& e : need_table())
      for (const auto& th : e.thing)
        if (rest == th) return from(e);
  }
  // A kind named outright: "i need a chair", "is there a sink", "where can i find the bin".
  for (const auto& p : kNeedKind) {
    std::string rest;
    if (!rest_after(p, rest)) continue;
    std::vector<std::string> rw = split(rest);
    if (rw.size() < 2 || (rw[0] != "a" && rw[0] != "an" && rw[0] != "the" && rw[0] != "some" && rw[0] != "any")) continue;
    const std::string name = join(rw, 1, rw.size());
    if (kind_fact(name) == nullptr) continue;
    out.kind = name;
    out.words = (std::string("aeiou").find(name[0]) != std::string::npos ? "an " : "a ") + name;
    return out;
  }
  return out;
}

// q45f (the user, 15 December: "find why a door fact fits washing hands"): a need's word matches the start of a word
// in what a thing is for ("wash" in "washing", "writ" in "writing"), and so "hand" matched "handle": thingpedia's
// "closing a doorway; opened by its handle" made a door half a fit for washing hands, and in his q45e run she showed
// Pat a silver door for it. Words that begin as a need's word does and mean something else do not count for it.
namespace {
bool need_words_strict = true;
const std::set<std::string> kFalseFriends = {"handle", "handles", "handled", "handling", "handy", "lightly", "situation",
                                              "situations", "situated", "restless", "restroom", "restrooms", "cookie", "cookies"};
}  // namespace
void set_need_words_strict(bool on) { need_words_strict = on; }
bool need_words_strict_on() { return need_words_strict; }

float need_fit(const std::string& about, const std::string& use) {
  std::vector<std::string> uw;
  std::string cur;
  for (unsigned char c : use + " ") {
    if (std::isalpha(c)) {
      cur.push_back(static_cast<char>(std::tolower(c)));
    } else if (!cur.empty()) {
      uw.push_back(cur);
      cur.clear();
    }
  }
  const std::vector<std::string> groups = split(about);
  if (groups.empty() || uw.empty()) return 0.f;
  int hit = 0;
  for (const auto& g : groups) {
    bool any = false;
    size_t at = 0;
    while (!any) {
      const size_t bar = g.find('|', at);
      const std::string way = g.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
      for (const auto& w : uw)
        if (!way.empty() && w.compare(0, way.size(), way) == 0 && !(need_words_strict && w.size() > way.size() && kFalseFriends.count(w))) any = true;
      if (bar == std::string::npos) break;
      at = bar + 1;
    }
    hit += any ? 1 : 0;
  }
  return static_cast<float>(hit) / static_cast<float>(groups.size());
}
const std::vector<std::string>& name_forms() { return kNameForms; }

std::string place_named(const std::string& heard) {
  std::vector<std::string> words = split(tidy_words(heard));
  // Her name may come first ("Tifa, this is the kitchen"): tidy_words keeps
  // a lone word, so trim a leading name or greeting here too.
  while (words.size() > 1 && is_filler(words.front())) words.erase(words.begin());
  const std::string tidy = join(words, 0, words.size());
  for (const auto& prefix : kPlacePrefixes) {
    if (tidy.compare(0, prefix.size(), prefix) != 0 || tidy.size() <= prefix.size() + 1 || tidy[prefix.size()] != ' ') continue;
    const std::string rest = tidy.substr(prefix.size() + 1);
    for (const auto& name : kPlaceNames)
      if (rest == name || rest == name + " room") return name;
  }
  return "";
}

bool says_her_name(const std::string& heard) {
  std::string s;
  for (unsigned char c : heard) {
    if (std::isalnum(c)) s.push_back(static_cast<char>(std::tolower(c)));
    else if (c != '\'') s.push_back(' ');
  }
  for (const auto& w : split(s))
    if (w == "tifa") return true;
  return false;
}

std::vector<std::string> all_phrases() {
  std::vector<std::string> out;
  auto add = [&](const std::string& p) {
    if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
  };
  for (const auto& k : kKnown) add(k);
  for (const auto& s : kSynonyms) add(s.first);
  for (const auto& s : kExactOnly) add(s.first);
  for (const auto& f : kFiller) add(f);
  // Iteration 14: telling her where she is.
  for (const auto& prefix : kPlacePrefixes)
    for (const auto& name : kPlaceNames) add(prefix + " " + name);
  // Quest 16: telling her what a thing is, and asking her.
  for (const auto& name : kind_names()) add(std::string("that is ") + (std::string("aeiou").find(name[0]) != std::string::npos ? "an " : "a ") + name);
  for (const std::string q : {"what is that", "what is this"}) add(q);
  // Quest 19: asking her about the thing her eyes are on.
  for (const std::string q : {"what is it for", "what is that for", "what does it do", "what does that do", "is it dangerous", "is that dangerous", "is it safe",
                              "what does it look like", "what does that look like"})
    add(q);
  // Quest 6: asking her about what she may not see.
  for (const auto& n : kPeopleNames) {
    add("where is " + n);
    add("when did you last see " + n);
  }
  for (const auto& c : kColourWords)
    for (const std::string t : {"ball", "box", "figure", "vase"}) add("where is the " + c + " " + t);
  for (const std::string t : {"dock", "stairs", "ball", "box"}) add("where is the " + t);
  for (const auto& name : kPlaceNames) add("what is in the " + name);
  for (const std::string n : {"one", "two", "three", "four", "five", "six"}) {
    add("what is on floor " + n);
    add("what is in room " + n);
  }
  for (const std::string f : {"what is upstairs", "what is downstairs", "what is on the floor above", "what is on the floor below",
                              "what is on the ground floor", "what is in the basement", "what is on the roof"})
    add(f);
  // Quest 21: someone's need, in the main ways of saying it.
  for (const auto& e : need_table()) {
    for (const auto& d : e.doing)
      for (size_t k = 0; k < 3; ++k) add(kNeedDoing[k] + " " + d);
    for (const auto& th : e.thing)
      for (size_t k = 0; k < 3; ++k) add(kNeedThing[k] + " " + th);
    for (const auto& s : e.state) add(s);
  }
  for (const auto& name : kind_names())
    for (size_t k = 0; k < 3; ++k) add(kNeedKind[k] + (std::string("aeiou").find(name[0]) != std::string::npos ? " an " : " a ") + name);
  return out;
}

std::string tidy_words(const std::string& heard) {
  std::string s;
  for (unsigned char c : heard) {
    if (std::isalnum(c)) s.push_back(static_cast<char>(std::tolower(c)));
    else if (c == '\'' ) continue;  // "what's" -> "whats", "don't" -> "dont"
    else s.push_back(' ');
  }
  std::vector<std::string> words = split(s);
  // Her name and politeness at either end say nothing about what is wanted,
  // unless they are all there is ("hello" is still a word to her).
  size_t from = 0, to = words.size();
  while (to - from > 1 && is_filler(words[from])) ++from;
  while (to - from > 1 && is_filler(words[to - 1])) --to;
  return join(words, from, to);
}

std::string canonical_word(const std::string& heard) {
  const std::string tidy = tidy_words(heard);
  if (tidy.empty()) return "";
  for (const auto& k : kKnown)
    if (tidy == k) return k == "thanks" ? "thank you" : k;
  for (const auto& syn : kSynonyms)
    if (tidy == syn.first) return syn.second;
  for (const auto& syn : kExactOnly)
    if (tidy == syn.first) return syn.second;
  const std::vector<std::string> words = split(tidy);
  // Said inside a longer sentence. A stop anywhere in it is a stop (safety
  // first); a refusal that carries a thank-you is a refusal; then the known
  // phrases, longest first; then other ways of saying them, phrases before
  // single words. A denial just before the phrase turns it round.
  // A phrase that is found but denied into nothing is passed over, so the
  // rest of the sentence still counts ("don't come here, go away" is go away).
  std::string result;
  auto found = [&](const std::string& phrase, const std::string& word) {
    const int at = find_phrase(words, phrase);
    if (at < 0) return false;
    result = denied(words, at) ? turned_round(word) : word;
    return !result.empty();
  };
  {
    const int at = find_phrase(words, "stop");
    if (at >= 0 && !denied(words, at)) return "stop";
  }
  if (find_phrase(words, "no thank you") >= 0 || find_phrase(words, "no thanks") >= 0) return "no";
  for (const auto& k : kKnown)
    if (found(k, k == "thanks" ? "thank you" : k)) return result;
  for (const auto& syn : kSynonyms)
    if (syn.first.find(' ') != std::string::npos && found(syn.first, syn.second)) return result;
  for (const auto& syn : kSynonyms)
    if (syn.first.find(' ') == std::string::npos && found(syn.first, syn.second)) return result;
  return "";
}

}  // namespace tifa
