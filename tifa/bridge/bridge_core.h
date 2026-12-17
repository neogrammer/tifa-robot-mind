// The bridge without its socket (Tifa on the Quest, phase 1). Everything
// tifa_bridge does between reading a line from the world and answering it
// lives here, so the same code serves the TCP program on a PC and the native
// library inside the Unity app on the headset (bridge/c_api.cpp), and later
// the robot. One JSON line in, one JSON line out, exactly the wire's.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "links.h"
#include "net.h"
#include "tifa/mind.h"
#include "tifa/web.h"

namespace tifa {
namespace bridge {

// What the program's flags set (bridge_main.cpp parses them into this; the
// library takes them as JSON with the same names, dashes as underscores).
struct BridgeOptions {
  std::uint64_t seed = 1;
  float threat = -1.f;               // as rolled unless given
  long mood_ticks = -1;
  int who_spoke_ticks = 0;  // 0: the mind's own three; a body with short ticks says how many she needs to look and see who spoke
  // Her advisor (Tifa on the Quest 19): her patience at a thing while a
  // question about it is out, and how long she gives a question before she
  // takes it for unanswered, in this body's ticks (0: the mind's own, which
  // are the text world's; a body of five ticks a second says 300 and 600:
  // a minute, and two); no_understanding: she asks nothing and takes no
  // card, whatever the body says of an advisor; wait_after: her hand goes
  // to a thing while the question is out, and she waits after.
  int linger_ticks = -1, ask_wait_ticks = 0;  // linger_ticks: -1 the mind's own, 0 she never waits
  bool no_understanding = false, wait_after = false;
  // 21 November: no_wiki, she looks nothing up on Wikipedia in her sleep (the mind's switch); wiki_wait_ticks, how long she
  // waits for one name's article (0: the mind's own).
  bool no_wiki = false;
  // 21 November, late evening: no_wiki_first, asleep her questions and her articles go in turn, as in q33 (the mind's set_wiki_first).
  bool no_wiki_first = false;
  int wiki_wait_ticks = 0;
  // 22 November (Quest 20): no_follow_hold, a "follow me" is weighed with the rest and lasts a while, as in q34 (the mind's
  // set_follow_holds); no_calls_answered, a call from where she sees nobody goes the iteration 15 way, as in q34
  // (set_calls_answered).
  bool no_follow_hold = false, no_calls_answered = false;
  // 23 November (Quest 21): no_needs_answered, someone's need is words she does not know, as in q35b (the mind's
  // set_needs_answered).
  bool no_needs_answered = false;
  // 23 November (Quest 22): no_hands, her hand that holds, doors and switches unused, as in q36 (the mind's set_hands).
  bool no_hands = false;
  // 24 November (Quest 23): no_lane, the body's word on its advisor's lane is not taken: one question at a time and her
  // patience at a thing, as in q37 (the mind's set_slow_lane). answer_ticks and doubt_ticks: her wait for a person's
  // answer to a question about a thing ("is it safe to touch?") and to a word asked back ("Did you say ...?"), in this
  // body's ticks (0: the mind's own 30 and 25, the text world's); both run from when her voice has finished the question
  // when the body says so (the observation's "speaking").
  bool no_lane = false;
  int answer_ticks = 0, doubt_ticks = 0;
  // 24 November (Quest 24): reflect, her reflection lane (the mind's set_reflection): thinking beside what she does,
  // a few small steps a tick. Off unless said: the mind as it was.
  bool reflect = false;
  // 25 November (Quest 25): soft_choice, her weighted, biased but random choice (the mind's set_soft_choice): at a
  // decision her dice are thrown over the options worth doing, each with its share. Off unless said: the mind as it
  // was. soft_warmth: how warm she runs, as a share of the usual (the mind's set_soft_scale; 1 unless said).
  bool soft_choice = false;
  float soft_warmth = 1.f;
  std::string memory_path;           // --memory: wake from it if it exists, save to it
  std::string type_text;             // --type INTP, or --type I70 N60 T80 P55
  bool type_given = false;
  std::string web_path;              // --web: the pretend internet
  std::string worldview_path;        // --worldview FILE (else worldview.json beside the program, else built in)
  std::string belief, lifestyle;     // --belief, --lifestyle
  bool no_drift = false;
  bool no_worldview = false;
  bool name_only = false;            // iteration 14
  std::string ears_address;          // --ears host:port (the tifa_ears program)
  std::string voice_address;         // --voice host:port (the tifa_voice program)
  // The library's world says her lines itself (Unity's bubble, a speech
  // program in the app): when no voice program is linked, each line the
  // voice gate lets through goes on the reply as "speak" (and "loud").
  bool speak_on_reply = false;
  // The study in her sleep (Tifa on the Quest 16): the bridge is the
  // stand-in reader for a world whose eyes keep pictures (an observation
  // with "reader"). It answers a picture she sends, study_ticks ticks
  // later, with the pretend internet's pages about the kind of thing in it
  // (tifa/web.h). It cannot see: what a picture shows it takes from the
  // picture's handle, which the sim's eyes write as NNNN_the-things-name.png
  // (the real reader, on the PC, looks at the picture). Its dirt, on dice
  // of its own: reader_wrong, the chance its search finds the thing's
  // look-alike; stray_page, the chance one page about the look-alike comes
  // with the right ones. no_reader: it answers nothing.
  bool no_reader = false;
  int study_ticks = 8;
  float reader_wrong = 0.1f;
  float stray_page = 0.25f;
};

// What a picture shows, by its handle, for the stand-in reader: the thing's
// name as the building gives it ("0012_coat-stand.png" gives "coat stand");
// "" for a handle that says nothing.
std::string shown_in_picture(const std::string& handle);

class BridgeCore {
 public:
  BridgeCore();
  ~BridgeCore();
  BridgeCore(const BridgeCore&) = delete;
  BridgeCore& operator=(const BridgeCore&) = delete;

  // Creates her (woken from the memory file, or newborn) and checks the
  // options; false with err on a bad option. What the program prints at
  // start is in take_log() afterwards.
  bool start(const BridgeOptions& opts, std::string& err);

  // One line from the world: an observation (the reply is her intent, with
  // feelings, mood, causes and the journal lines since the last reply) or a
  // {"cmd": ...} line (its reply). Always a JSON line, errors included.
  std::string exchange(const std::string& line);

  // The words typed into the bridge's window, answered as text (the same
  // text the program prints): say, journal, memory, sources, state,
  // worldview, save, sleep, help.
  std::string console(const std::string& words);

  // Lines the program would have printed since the last call (start-up
  // notes, saves, the ears' notes). Each ends with '\n'.
  std::string take_log();

  // The memory file, if there is one (why is for the log).
  void save(const char* why);

  // The journal lines printed as they are sent to the world (the program
  // does; the library's world shows them itself).
  void set_echo_journal(bool on) { echo_journal_ = on; }

  // When the world connects anew: the gaze and the journal cursor start over.
  void world_connected();
  void world_disconnected();

  const Mind& mind() const { return *mind_; }
  Mind& mind() { return *mind_; }
  bool started() const { return mind_ != nullptr; }
  bool woke() const { return woke_; }   // from the memory file, not newborn
  const BridgeOptions& options() const { return opts_; }

 private:
  std::string gaze_lines() const;
  std::string reply_to_cmd(const json::Value& v);
  std::string reply_to_observation(const json::Value& v);
  void log(const std::string& line);

  BridgeOptions opts_;
  std::unique_ptr<Mind> mind_;
  Worldview worldview_;
  std::string worldview_where_;
  std::vector<WebPage> pages_;
  net::Link ears_, voice_;
  bool net_started_ = false;
  bool woke_ = false;                   // woken from the memory file (not newborn)
  VoiceGate voice_gate_;
  Intent last_intent_;
  View last_view_;
  std::vector<ReadItem> pending_read_;  // what her last look-up found, for the next tick
  // Quest 16: the stand-in reader's answers on their way (each with the
  // tick it arrives), how often each picture was sent, and its counts.
  struct StudyAnswer {
    long due = 0;
    std::vector<ReadItem> pages;
  };
  std::vector<StudyAnswer> study_answers_;
  std::map<std::string, int> study_sent_;
  int studies_asked_ = 0, studies_wrong_ = 0;
  size_t journal_sent_ = 0;
  long ticks_seen_ = 0;
  bool echo_journal_ = false;
  std::string log_;
};

// bridge_main.cpp's flag parsing, shared with the tests: argv to options.
// Returns false with err on an unknown or incomplete flag.
bool parse_args(int argc, char** argv, BridgeOptions& opts, int& port, std::string& err);

// The library's JSON options to BridgeOptions (the flag names with
// underscores: memory, web, worldview, seed, threat, mood_ticks, type,
// belief, lifestyle, no_drift, no_worldview, name_only, ears, voice,
// speak_on_reply). Returns false with err on bad JSON or a wrong type.
bool options_from_json(const std::string& text, BridgeOptions& opts, std::string& err);

}  // namespace bridge
}  // namespace tifa
