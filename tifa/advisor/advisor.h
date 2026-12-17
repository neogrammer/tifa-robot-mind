// The advisor (the world model, phase 1): Tifa's line to the language model
// on the Raspberry Pi 5 (the tifa-llm service: llama-server's chat
// completions). It suggests; she decides. Nothing here acts.
//
// What she knows goes to the model in layers, steadiest first: the
// instructions, who she is, the area (her long term memory of it), what is
// around her (working memory), the thing in focus (focus memory), and last
// the question. The server keeps the last prompt it read, so a request reads
// only what changed since the one before: a new question costs its own
// words, a new focus a little more, a new area most.
//
// Suggestions come one at a time, a request each, on a thread of the
// advisor's own: each is queued the moment it arrives, and the next is asked
// for with the ones before it named, so that it is a different one. The
// thinker takes them from the queue when it likes (take() never waits). A
// new situation (ask) supersedes the old: the request in flight is dropped
// (the server stops working on it when the connection closes) and whatever
// is still queued for the old situation is let go.
//
// When the server cannot be reached (the Pi off, another network, the
// service starting) the advisor tries again every few seconds for as long as
// the situation stands. When it refuses (a wrong key, a request it cannot
// take), or answers with something that is not a suggestion, the situation
// is given up and status() says why.
//
// Every public function may be called from any thread.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tifa {
namespace advisor {

// How to reach the server and what to ask of it. The defaults suit the
// tifa-llm service on the Pi 5, all but the key.
struct Options {
  std::string host = "192.168.0.7";  // the Pi 5 (wifibodypi): an address, or a name the network knows
  int port = 8080;
  std::string key;           // the server's API key (its --api-key-file); empty: none is sent
  std::string model;         // the request's "model"; empty: left out (llama-server serves one model)
  std::string instructions;  // the first layer; empty: default_instructions()
  int suggestions = 3;       // for each situation, a request each
  int max_tokens = 120;      // for each suggestion: enough for the longest action and reason
  int action_chars = 80;     // the longest action
  int reason_chars = 160;    // the longest reason; 0: no reason asked for (a faster answer)
  int card_tokens = 240;     // for a card (Context::schema): enough for its fields
  int connect_ms = 2000;     // to connect
  int answer_ms = 180000;    // for a whole answer: the prompt read, the suggestion written
  int retry_ms = 10000;      // before trying again when the server could not be reached
};

// What she knows now, in layers, steadiest first. Any of them may be empty.
struct Context {
  std::string persona;   // who she is
  std::string area;      // what she knows of this area (long term memory)
  std::string working;   // what is around her now (working memory)
  std::string focus;     // the thing in focus, and what it brings to mind (focus memory)
  std::string question;  // empty: "What could she do next?"
  // When given, every suggestion is one of these, word for word (the
  // server's grammar allows nothing else), and none is suggested twice: the
  // thinker's own options, ranked one at a time, the best first.
  std::vector<std::string> choices;
  // A card (Tifa on the Quest 19): her own question about a thing, answered
  // once, in a form of her own. `schema` is that form, a JSON schema as
  // text (llama-server turns it into a grammar: nothing else can be
  // written); the answer comes back whole, as the JSON object the model
  // wrote (Suggestion::answer), with no action, confidence or reason of
  // the advisor's own. `instructions`: the first layer for this situation,
  // in place of the options' (empty: the options', or the default).
  std::string schema;
  std::string instructions;
  // Her picture of the thing (19 November: the model on the Pi is to be one
  // that sees): a PNG, as base64 text, or empty. It rides in her question,
  // before the words, as an image the server's vision model looks at (a
  // server started without one answers with an error: say no picture to a
  // model that reads words only). Only the picture goes: never its file's
  // name, which in the sim says what the thing is.
  std::string picture;

  bool same_as(const Context& o) const {
    return persona == o.persona && area == o.area && working == o.working && focus == o.focus && question == o.question &&
           choices == o.choices && schema == o.schema && instructions == o.instructions && picture == o.picture;
  }
};

struct Suggestion {
  std::uint64_t context = 0;  // the ask() it answers
  int index = 0;              // 1 for the first suggestion for it, then 2, 3
  std::string action;         // what she could do, in a few words
  int confidence = 0;         // how good an idea the model thinks it is: a whole percent, 0 to 100
  std::string reason;         // why, in a sentence (empty when Options::reason_chars is 0)
  std::string answer;         // a card (Context::schema): the JSON object the model wrote, as text; else empty
  int read = 0;               // prompt tokens the server read for it (what changed)
  int cached = 0;             // prompt tokens it had already (its prompt cache)
  int tokens = 0;             // tokens it wrote
  double seconds = 0;         // the request, from connecting to the whole answer
};

struct Status {
  std::uint64_t context = 0;  // the newest ask() (0: none yet)
  bool busy = false;          // working on it: a request in flight, or waiting to try again
  int given = 0;              // suggestions given for it so far
  int wanted = 0;             // suggestions it will be given at most
  bool reachable = false;     // the last request reached the server
  int requests = 0;           // requests made since the advisor was
  int failed = 0;             // of those, the ones that brought no suggestion
  std::string error;          // why the last one failed; empty since one that worked
};

// The first layer when Options::instructions is empty (with the reason
// asked for, or not).
std::string default_instructions(bool with_reason = true);

// The chat completion request for the next suggestion for c, `already`
// being the actions suggested for it so far. Public for the tests.
std::string request_body(const Context& c, const std::vector<std::string>& already, const Options& o);

// The suggestion in a chat completion answer: the action, its confidence as
// a whole percent, the reason, and the server's counts. False with the
// reason in err. Public for the tests.
bool parse_answer(const std::string& body, Suggestion& s, std::string& err);
// The same for a card (Context::schema): the JSON object the model wrote is
// the answer, whatever it holds.
bool parse_card(const std::string& body, Suggestion& s, std::string& err);

class Advisor {
 public:
  explicit Advisor(const Options& o);
  // Drops the request in flight and waits for the thread, a moment at most
  // (longer only while a host name is being looked up).
  ~Advisor();
  Advisor(const Advisor&) = delete;  // it owns a thread: one owner
  Advisor& operator=(const Advisor&) = delete;

  // A new situation: suggestions for it from now on, and none more for the
  // one before (what is queued for it is let go). Returns its number, which
  // each Suggestion for it carries. The same situation asked again while it
  // stands keeps its number and changes nothing, so an app may ask every
  // frame with what she knows.
  std::uint64_t ask(const Context& c);
  // No more suggestions until the next ask(): the request in flight is
  // dropped. What is queued stays to be taken.
  void stop();
  // The suggestions that have arrived since the last take(), oldest first.
  // Never waits.
  std::vector<Suggestion> take();
  Status status() const;
  // What happened since the last call (requests, answers, failures), a line
  // each; empty when nothing did.
  std::string take_log();

 private:
  void run();
  void work(std::uint64_t id, const Context& c);
  bool dropped(std::uint64_t id) const;      // no longer wanted: superseded, stopped or quitting
  bool wait_to_retry(std::uint64_t id);      // false when dropped meanwhile
  void note(const std::string& line);
  void failed(const std::string& why);

  const Options opt_;
  mutable std::mutex mu_;
  std::condition_variable wake_;
  Context context_;           // the newest situation
  std::uint64_t newest_ = 0;  // its number (0: none yet)
  std::uint64_t next_ = 1;
  bool fresh_ = false;        // asked, and not yet taken up by the thread
  bool stopped_ = false;
  bool quit_ = false;
  std::deque<Suggestion> queue_;
  Status status_;
  std::string log_;
#ifdef _WIN32
  bool winsock_ = false;      // Winsock started by this advisor (and so stopped by it)
#endif
  std::thread thread_;        // last: started when the rest is ready
};

}  // namespace advisor
}  // namespace tifa
