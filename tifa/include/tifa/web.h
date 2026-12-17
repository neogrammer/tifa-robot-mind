// The pretend internet (iteration 8): pages a world hands to Tifa when she
// looks something up. Each page is from a site, is about things with some
// qualities, and says touching them hurts ("careful") or is fine ("safe").
// Some pages are right and some are wrong, as on the real web.
//
// The headless world and the bridge (--web FILE) use these same pages and
// the same matching, so a page file written for Unity reads the same in the
// text world. A file is {"pages": [ {"site": ..., "about": [qualities],
// "says": ..., "text": ...}, ... ]}, with qualities as in an observation.
#pragma once

#include <string>
#include <vector>

#include "tifa/core.h"
#include "tifa/json_min.h"

namespace tifa {

using WebPage = ReadItem;

// Pages from {"pages": [...]}, or from a bare array of pages.
bool web_from_json(const json::Value& v, std::vector<WebPage>& pages, std::string& err);
bool load_web(const std::string& path, std::vector<WebPage>& pages, std::string& err);

// A quality a page is about is on the thing: the same key with the same tag,
// or a number within 0.15 of it.
bool quality_matches(const Quality& want, const std::vector<Quality>& have);

// The pages about a thing with these qualities: every quality a page names is
// one the thing has. A page about nothing in particular matches nothing.
std::vector<ReadItem> look_up(const std::vector<WebPage>& pages, const std::vector<Quality>& thing);

// The pretend internet grown (Tifa on the Quest 16): what the web says of
// the kinds of things in her building, a page a site and a kind, some of it
// wrong, as on the real web. It is what the stand-in reader answers a
// picture with, in the text world and through the bridge alike, so that the
// two worlds read the same pages. The real reader (a vision language model
// with a web search, on the PC) answers in the same form.
//
// A kind has a name the web knows it by ("stove"), a shape, what a push does
// to such a thing as a rule, whether touching it hurts, what it is for, the
// room it is found in, and the kind a picture of it is most easily taken for.
struct KindFacts {
  const char* name;
  const char* shape;    // box | round | upright | flat
  const char* push;     // stays | gives | goes on | comes back
  const char* touch;    // careful (it hurts), warm (harmless, but some sites warn), "" (nothing to say)
  const char* use;      // what it is for
  const char* belongs;  // the room it is found in
  const char* like;     // the kind a picture of it is most easily taken for
};
const std::vector<KindFacts>& kind_facts();
const KindFacts* kind_fact(const std::string& kind);
// Every kind's name, in the table's order (for the ears' grammar: the names
// a person can tell her).
std::vector<std::string> kind_names();
// The web's name for a thing of the building, from the name the building
// gives it: the same but for four the building names by their look ("hot
// big silver box" is an oven to the web). "" for a name the web has nothing on.
std::string web_kind(const std::string& thing_name);
// What a kind is a kind of ("chair": "furniture"; "" where the web has no
// word for it): the level above the name (Tifa on the Quest 17).
std::string kind_family(const std::string& kind);
// Every family there is, in the table's order (Quest 19: the card's form).
std::vector<std::string> kind_families();
// Every page of the pretend internet about one kind, each with its `kind`
// set: the sites that know it, in a fixed order.
std::vector<WebPage> kind_pages(const std::string& kind);
// What a study of a picture of a thing of this kind brings back, each page
// carrying the picture's handle: the pages about the kind; `wrong`, the
// search found its look-alike instead (every page is about that); `stray`,
// one page about its look-alike came with the right ones. Nothing for a kind
// the web has nothing on.
std::vector<ReadItem> study_pages(const std::string& kind, const std::string& picture, bool wrong, bool stray);
// Her advisor's card for a thing (Tifa on the Quest 19): what a language
// model says of a thing she describes to it, in the form her mind takes
// (ReadItem::asked). `kind` is the kind it answers about (the web's name
// for it), `asked` the handle of her question, `fits` whether what she told
// it of the thing fits that kind, `sure` how sure it says it is (0 to 1).
// It says what the web's best pages say of the kind: what it is for, where
// it is found, what a push does, what it is a kind of, whether touching it
// hurts ("careful" for what burns, "safe" for the rest), whether a body
// that can push but not hold can use it ("can": push, for what a push
// moves; no), and that she does not need it for what she is doing ("need":
// no: nothing she does yet needs a thing). For a kind the web has nothing
// on: a card that names nothing, sure of nothing. The stand-in for her
// advisor in the text world answers with these; the real one, on the Pi,
// answers in the same form.
ReadItem advisor_card(const std::string& kind, const std::string& asked, bool fits, float sure);
// A look of her eyes' matcher at a picture of hers (19 November; kEyesSite):
// the name it looks most like ("" none) and its share of the vote.
ReadItem eyes_look(const std::string& kind, const std::string& picture, float sure);
// The card over the wire, for the real advisor (the language model on the
// Pi, asked through tifa/advisor). card_schema: the form it answers in, a
// JSON schema as text, its fields named so that they are written in the
// order wanted (a_name first: what the thing is, one of the names her ears
// and the web know, or "unknown"; b_sure, a whole percent; c_kind_of;
// d_for; e_found_in; f_push: stays | gives | goes on | comes back; g_touch:
// safe | careful; h_can_use: push | no; i_need: yes | no; j_fits: yes | no).
// card_instructions: the first layer of her question to it. card_from_answer:
// the card in the JSON object it wrote, for her question `asked`: only what
// is in her own form is taken (a name the web does not know is no name, a
// push or a touch in other words is left out). False with the reason when
// the answer is no JSON object.
std::string card_schema();
// With her picture (19 November: a model that sees): one sentence more, to look at the picture first and to take the
// warmth, which no picture shows, from her words.
std::string card_instructions(bool with_picture = false);
bool card_from_answer(const json::Value& answer, const std::string& asked, ReadItem& card, std::string& err);
// The stand-in advisor's card (above) as the real model on the Pi answered all 26 of her questions on 19 November: "safe to
// touch" whatever the thing (21 November: Config::advisor_warns false in the text world).
ReadItem advisor_card_never_warns(const std::string& kind, const std::string& asked, bool fits, float sure);

// Wikipedia by name in her sleep (21 November; kWikiSite). wiki_title: the
// article's title for one of her names ("stove" is Wikipedia's "Kitchen
// stove"; a name the table does not have is its own title, first letter up),
// as found on 21 November by asking Wikipedia for each of her 67 names.
// wiki_instructions: the first layer of the question that hands the
// article's summary to the language model on the Pi, which reads it into
// her card's form (card_schema). wiki_from_answer: the page in the JSON
// object it wrote, for the name she looked up: `kind` that name always;
// claims "use", "belongs", "push" and "is" as a page's, and `says` "careful"
// when it says such things can hurt (never "safe"). An answer that is no
// JSON object (no article, or none read), or one that says the article is
// about something else, is a page with nothing on it. wiki_page: the text
// world's stand-in, from the kind table: the article read right, or (`right`
// false) misread as the model may (what a push does and whether it hurts as
// for the kind's look-alike); with `found` false, no article.
std::string wiki_title(const std::string& name);
std::string wiki_instructions();
bool wiki_from_answer(const json::Value& answer, const std::string& name, ReadItem& page, std::string& err);
ReadItem wiki_page(const std::string& name, bool found, bool right);

}  // namespace tifa
