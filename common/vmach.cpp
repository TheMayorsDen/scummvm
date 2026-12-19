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

const JSONArray &cs = a["all"]->asArray();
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
