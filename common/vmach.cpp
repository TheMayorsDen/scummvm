#include "common/vmach.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/file.h"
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
File f;
String name = "vmach_" + gameId + ".json";
if (!f.open(Path(name))) {
debug("VMACH: %s not found", name.c_str());
return false;
}

String text;
uint32 size = f.size();
for (uint32 i = 0; i < size; i++)
text += (char)f.readByte();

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
return String::format("Achievement unlocked!\n\n%s (%d)", a.title.c_str(), a.points);
}

String VMAchievements::poll(VarReader *r) {
String msg;
for (uint i = 0; i < _list.size(); i++) {
if (!_list[i].unlocked && check(_list[i], r)) {
if (!msg.empty())
msg += "\n\n";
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
