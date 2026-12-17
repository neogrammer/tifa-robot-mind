// Understanding (Quest 29, 14 December 2026): a small, fast language model that turns a whole sentence someone said
// into her own format. Her ears know a fixed list of phrases (a grammar) and her mind a table of the needs people
// name; a sentence outside them was keyword matching at best ("where can I wash my hands" took her to the washing
// machines, "don't touch" became "careful", about nothing). Here the sentence the ears' free recognizer heard goes to a
// small model (a 1B to 3B model on the Pi 5, a server of its own beside tifa-llm: understand-setup.sh), and what comes
// back can only be her format: the server is given a JSON schema and writes nothing else.
//
//   {"phrase": one of her phrases, or "none";
//    "need": one of the needs she knows by its words ("for washing hands"), or "none";
//    "thing": the thing named, a few words, or "";
//    "negated": true when they said not to}
//
// It is asked once a sentence, in a second or two, through the advisor's own connection (a card: Context::schema), so
// it shares the advisor's thread, retries and status. The ears' phrase and confidence stand when the model is not
// there: she is whole without it, as without her advisor.
#pragma once

#include "advisor.h"

#include <string>
#include <vector>

namespace tifa {
namespace advisor {

struct Meaning {
  std::string phrase;  // one of her phrases, or empty ("none")
  std::string need;    // one of the needs she knows, by its words, or empty
  std::string thing;   // what thing they named, or empty
  bool negated = false;
};

// The options for the understanding server: the Pi 5, port 8083, short answers, no reason, quick to give up.
Options understand_options(const std::string& host = "192.168.0.7", int port = 8083);

// The schema (a JSON schema as text): phrase and need are each one of the lists given, word for word, or "none".
std::string understand_schema(const std::vector<std::string>& phrases, const std::vector<std::string>& needs);

// The first layer: what the model is for, in a few lines.
std::string understand_instructions();

// The card for one sentence (the advisor's Context): the schema, the instructions, and the sentence as the question.
Context understand_context(const std::string& sentence, const std::vector<std::string>& phrases, const std::vector<std::string>& needs);

// The model's answer (Suggestion::answer) read into a Meaning; anything not on the lists is dropped (the schema
// allows nothing else, but a server without it might). False, with the reason in err, when it is not such an object.
bool parse_meaning(const std::string& answer, const std::vector<std::string>& phrases, const std::vector<std::string>& needs,
                   Meaning& m, std::string& err);

}  // namespace advisor
}  // namespace tifa
