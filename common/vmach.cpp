#include "common/vmach.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/system.h"
#include "common/formats/json.h"

namespace Common {

static int parseOp(const String &s) {
if (s == "==") return 0;
if (s == "!=") return 1;
if (s == ">")  return 2;
if (s == ">=") return 3;
if (s == "<")  return 4;
return 5;
}

bool VMAchievements::load(const String &gameId) {
String name = "vmach_" + gameId + ".json";
SeekableReadStream *s = nullptr;

// 1. Next to the game files (or anywhere in the search path)
if (File::exists(Path(name))) {
File *f = new File();
if (f->open(Path(name)))
s = f;
else
delete f;
}

// 2. Folder named by vmach_sets in scummvm.ini (e.g. the repo's vmach-sets folder)
if (!s && ConfMan.hasKey("vmach_sets")) {
FSNode node = FSNode(ConfMan.getPath("vmach_sets")).getChild(name);
if (node.exists())
s = node.createReadStream();
}

if (!s) {
debug("VMACH: %s not found", name.c_str());
return false;
}

uint32 size = s->size();
char *buf = new char[size + 1];
uint32 got = s->read(buf, size);
buf[got] = 0;
String text(buf);
delete[] buf;
delete s;

JSONValue *root = JSON::parse(text.c_str());
if (!root || !root->isObject()) {
warning("VMACH: bad JSON in %s", name.c_str());
delete root;
return false;
}

const JSONObject &o = root->asObject();
if (!o.contains("achievements")) { delete root; return false; }
const JSONArray &arr = o["achievements"]->asArray();

for (uint i = 0; i < arr.size(); i++) {
const JSONObject &a = arr[i]->asObject();
Ach ach;
ach.id       = a["id"]->asString();
ach.title    = a["title"]->asString();
ach.points   = (int)a["points"]->asIntegerNumber();
ach.unlocked = ConfMan.hasKey("vmach_" + ach.id);

ach.isEvent = a.contains("event");
if (ach.isEvent) {
const JSONObject &e = a["event"]->asObject();
ach.ev.verb  = e.contains("verb") ? (int)e["verb"]->asIntegerNumber() : -1;
ach.ev.a     = e.contains("a")    ? (int)e["a"]->asIntegerNumber()    : -1;
ach.ev.b     = e.contains("b")    ? (int)e["b"]->asIntegerNumber()    : -1;
ach.ev.ego   = e.contains("ego")  ? (int)e["ego"]->asIntegerNumber()  : -1;
ach.ev.room  = e.contains("room") ? (int)e["room"]->asIntegerNumber() : -1;
ach.ev.count = e.contains("count") ? (int)e["count"]->asIntegerNumber() : 1;
ach.ev.kind = 0;
if (e.contains("pickup")) {
ach.ev.kind = 1;
ach.ev.a = (int)e["pickup"]->asIntegerNumber();
}
ach.ev.either = e.contains("either") && e["either"]->isBool() && e["either"]->asBool();
// distinct: 1 = count distinct values of A, 2 = distinct values of B
ach.ev.distinct = 0;
if (e.contains("distinct")) {
String d = e["distinct"]->asString();
ach.ev.distinct = (d == "a") ? 1 : (d == "b") ? 2 : 0;
}
}
const JSONArray empty;
const JSONArray &cs = a.contains("all") ? a["all"]->asArray() : empty;
for (uint j = 0; j < cs.size(); j++) {
const JSONObject &c = cs[j]->asObject();
Cond cd;
cd.owner = c.contains("owner");
cd.var   = (int)c[cd.owner ? "owner" : "var"]->asIntegerNumber();
cd.op    = parseOp(c["op"]->asString());
cd.value = (int)c["value"]->asIntegerNumber();
ach.all.push_back(cd);
}
_list.push_back(ach);
}
delete root;
debug("VMACH: loaded %u achievements", _list.size());
return true;
}

bool VMAchievements::check(const Ach &a, VarReader *r) {
if (a.isEvent)
return false;
for (uint i = 0; i < a.all.size(); i++) {
int v = a.all[i].owner ? r->readOwner(a.all[i].var) : r->readVar(a.all[i].var);
int t = a.all[i].value;
bool ok;
switch (a.all[i].op) {
case 0:  ok = (v == t); break;
case 1:  ok = (v != t); break;
case 2:  ok = (v >  t); break;
case 3:  ok = (v >= t); break;
case 4:  ok = (v <  t); break;
default: ok = (v <= t); break;
}
if (!ok)
return false;
}
return true;
}

String VMAchievements::unlock(Ach &a) {
a.unlocked = true;
ConfMan.setBool("vmach_" + a.id, true);
ConfMan.flushToDisk();
debug("VMACH: UNLOCKED %s", a.id.c_str());
return String::format("Achievement unlocked: %s (%d)", a.title.c_str(), a.points);
}

String VMAchievements::poll(VarReader *r) {
String msg;
for (uint i = 0; i < _list.size(); i++) {
if (!_list[i].unlocked && check(_list[i], r)) {
if (!msg.empty())
msg += "\n";
msg += unlock(_list[i]);
}
}
return msg;
}

String VMAchievements::onSentence(int verb, int a, int b, int ego, int room) {
// Verb 80 is the reversed form of "Use" (Use B with A).
if (verb == 80) {
verb = 7;
int tmp = a; a = b; b = tmp;
}
String msg;
for (uint i = 0; i < _list.size(); i++) {
Ach &ach = _list[i];
if (ach.unlocked || !ach.isEvent || ach.ev.kind != 0)
continue;
const Event &e = ach.ev;
if (e.verb != -1 && e.verb != verb) continue;
if (e.ego  != -1 && e.ego  != ego)  continue;
if (e.room != -1 && e.room != room) continue;
bool match = (e.a == -1 || e.a == a) && (e.b == -1 || e.b == b);
if (!match && e.either)
match = (e.a == -1 || e.a == b) && (e.b == -1 || e.b == a);
if (!match)
continue;

bool done = false;
if (e.count <= 1 && !e.distinct) {
done = true;
} else {
String key = "vmach_cnt_" + ach.id;
String saved = ConfMan.hasKey(key) ? ConfMan.get(key) : String();
if (e.distinct) {
int v = (e.distinct == 1) ? a : b;
String tok = String::format("%d", v);
String padded = "," + saved + ",";
if (padded.find("," + tok + ",") == String::npos) {
saved += (saved.empty() ? "" : ",") + tok;
ConfMan.set(key, saved);
}
int n = 0;
if (!saved.empty()) {
n = 1;
for (uint k = 0; k < saved.size(); k++)
if (saved[k] == ',') n++;
}
debug("VMACH: %s progress %d/%d", ach.id.c_str(), n, e.count);
done = n >= e.count;
} else {
int n = saved.empty() ? 0 : (int)saved.asUint64();
n++;
ConfMan.set(key, String::format("%d", n));
debug("VMACH: %s progress %d/%d", ach.id.c_str(), n, e.count);
done = n >= e.count;
}
ConfMan.flushToDisk();
}
if (done) {
if (!msg.empty())
msg += "\n";
msg += unlock(ach);
}
}
return msg;
}

static DumpFile *s_logFile = nullptr;
static bool s_logTried = false;

// Writes to the Output window and, if "vmach_log" is set in scummvm.ini,
// to that file as well. The file is created once per ScummVM run.
void VMAchievements::logLine(const String &s) {
debug("%s", s.c_str());
if (!s_logTried) {
s_logTried = true;
if (ConfMan.hasKey("vmach_log")) {
DumpFile *f = new DumpFile();
if (f->open(ConfMan.getPath("vmach_log"), true))
s_logFile = f;
else
delete f;
}
}
if (s_logFile) {
s_logFile->writeString(s);
s_logFile->writeByte('\n');
s_logFile->flush();
}
}

String VMAchievements::cleanName(const unsigned char *name) {
if (!name)
return String("-");
String n((const char *)name);
while (!n.empty() && n.lastChar() == '@')
n.deleteLastChar();
return n.empty() ? String("-") : n;
}

String VMAchievements::onPickup(int obj) {
String msg;
for (uint i = 0; i < _list.size(); i++) {
Ach &ach = _list[i];
if (ach.unlocked || !ach.isEvent || ach.ev.kind != 1 || ach.ev.a != obj)
continue;
if (!msg.empty())
msg += "\n";
msg += unlock(ach);
}
return msg;
}

void VMAchievements::dumpChanges(VarReader *r, int maxVar) {
if (_last.empty())
for (int i = 0; i < maxVar; i++)
_last.push_back(r->readVar(i));
for (int i = 0; i < maxVar; i++) {
int v = r->readVar(i);
if (v != _last[i]) {
debug("VMACH var %d: %d -> %d", i, _last[i], v);
_last[i] = v;
}
}
}

} // namespace Common
