// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// GCF client for the head unit's own connection manager (ConnMngrService / NetworkingService), over /dev/scp_pss.
//
// The same frames and library calls as the factory /opt/conn/bin/sendcall, but the replies are returned whole
// (sendcall only turns the integer `result` into its exit status). Car-proven:
//   CTRL REGS <me> GCF_Version='1.0' INFO='' VERSION='' CONFIG={  };   CTRL REGA <me> ADDR=<me>;   CTRL REGF <me> ;
//   CALL <me>:<seq> <Method> key='str' key=INT key={ list };
//   reply: RESP <me>:<seq> <Method> <echoed params> ... result=N;
// The car libraries are loaded at run time (libsac.so needs libpal_core.so, which needs StarRec_TraceOut_trace from
// libtools_common.so: open libtools_common first). They resolve through LD_LIBRARY_PATH=/opt/conn/lib, so this is only
// used from the one-shot `nbt-aad --wfd-own` child, which the daemon starts with that set - never inside the daemon.
#ifndef GCF_CLIENT_HPP
#define GCF_CLIENT_HPP

#include <string>
#include <vector>

namespace nbt {

class GcfClient {
public:
    GcfClient();
    // Loads the car libraries, opens /dev/scp_pss and registers as "<name>_<pid>"; false + why on failure.
    bool open(const char* name, std::string& why);
    // One CALL; returns the reply that names our client and the method (empty on timeout). Other messages are
    // skipped. `params` without the trailing ';'.
    std::string call(const std::string& method, const std::string& params, int timeoutSec);
    // The next "EVNT ..." message (also one that came in during a call()), false after `sec` without one.
    bool event(std::string& msg, double sec);
    // An answer to `method` that came after its call() had given up. Seen by call() and event(), each given out once.
    bool late(const std::string& method, std::string& reply);
    const std::string& me() const { return me_; }
    // The car's router has ended the connection: call() and event() bring nothing any more. reopen() makes a new one; what was
    // registered over the old one has to be registered again.
    bool dead() const;
    bool reopen(std::string& why);

private:
    bool connect(std::string& why);
    std::string me_;
    unsigned seq_;
    std::vector<std::string> events_;   // came in while call() waited for its reply
    std::vector<std::string> late_;     // answers to calls given up before
    void keepLate(const std::string& m);
};

// ---- reply parsing (pure, host-tested) ----------------------------------------------------------------------
// Raw text of `key=value` in a reply: a '...' string with the quotes, a {..} list, or a bare token.
bool gcfField(const std::string& msg, const std::string& key, std::string& value);
// `result=N` of a reply, -9999 when absent.
int gcfResult(const std::string& msg);
// The message answers our call number `seq`. One without a number counts when it names us and the method; one with the number
// of another call never does.
bool gcfAnswers(const std::string& msg, const std::string& me, const std::string& seq, const std::string& method);
// False: the text in `key` has a ' of its own, so gcfField() has cut it off or run past its end.
bool gcfWhole(const std::string& msg, const std::string& key);
// '...' -> ... (unchanged when not quoted).
std::string gcfUnquote(const std::string& v);

} // namespace nbt

#endif // GCF_CLIENT_HPP
