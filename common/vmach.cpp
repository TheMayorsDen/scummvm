#include "common/vmach.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/system.h"
#include "common/util.h"
#include "graphics/surface.h"
#include "graphics/font.h"
#include "graphics/fontman.h"
#include "graphics/paletteman.h"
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
ach.desc     = a.contains("desc") ? a["desc"]->asString() : String();
ach.points   = (int)a["points"]->asIntegerNumber();
ach.unlocked = ConfMan.hasKey("vmach_" + ach.id);

ach.isEvent = a.contains("event");
if (ach.isEvent) {
const JSONObject &e = a["event"]->asObject();
ach.ev.verb  = e.contains("verb") ? (int)e["verb"]->asIntegerNumber() : -1;
ach.ev.a = -1;
ach.ev.b = -1;
if (e.contains("a")) {
if (e["a"]->isArray()) {
const JSONArray &arrA = e["a"]->asArray();
for (uint k = 0; k < arrA.size(); k++)
ach.ev.anyA.push_back((int)arrA[k]->asIntegerNumber());
} else {
ach.ev.a = (int)e["a"]->asIntegerNumber();
}
}
if (e.contains("b")) {
if (e["b"]->isArray()) {
const JSONArray &arrB = e["b"]->asArray();
for (uint k = 0; k < arrB.size(); k++)
ach.ev.anyB.push_back((int)arrB[k]->asIntegerNumber());
} else {
ach.ev.b = (int)e["b"]->asIntegerNumber();
}
}
ach.ev.ego   = e.contains("ego")  ? (int)e["ego"]->asIntegerNumber()  : -1;
ach.ev.room  = e.contains("room") ? (int)e["room"]->asIntegerNumber() : -1;
ach.ev.countAll = false;
ach.ev.firstRoom = e.contains("first_room") ? (int)e["first_room"]->asIntegerNumber() : -1;
if (e.contains("only_rooms") && e["only_rooms"]->isArray()) {
const JSONArray &orr = e["only_rooms"]->asArray();
for (uint q = 0; q < orr.size(); q++)
ach.ev.onlyRooms.push_back((int)orr[q]->asIntegerNumber());
}
if (e.contains("not_rooms") && e["not_rooms"]->isArray()) {
const JSONArray &nrr = e["not_rooms"]->asArray();
for (uint q = 0; q < nrr.size(); q++)
ach.ev.forbidRooms.push_back((int)nrr[q]->asIntegerNumber());
}
ach.ev.count = 1;
if (e.contains("count")) {
if (e["count"]->isString())
ach.ev.countAll = true;
else
ach.ev.count = (int)e["count"]->asIntegerNumber();
}
if (e.contains("a_groups")) {
const JSONArray &gA = e["a_groups"]->asArray();
for (uint k = 0; k < gA.size(); k++) {
const JSONArray &ga2 = gA[k]->asArray();
Array<int> grpA;
for (uint m = 0; m < ga2.size(); m++)
grpA.push_back((int)ga2[m]->asIntegerNumber());
ach.ev.groupsA.push_back(grpA);
}
}
if (e.contains("b_groups")) {
const JSONArray &gB = e["b_groups"]->asArray();
for (uint k = 0; k < gB.size(); k++) {
const JSONArray &gb2 = gB[k]->asArray();
Array<int> grpB;
for (uint m = 0; m < gb2.size(); m++)
grpB.push_back((int)gb2[m]->asIntegerNumber());
ach.ev.groupsB.push_back(grpB);
}
}
ach.ev.kind = 0;
if (e.contains("pickup")) {
ach.ev.kind = 1;
ach.ev.a = (int)e["pickup"]->asIntegerNumber();
}
if (e.contains("room_enter")) {
ach.ev.kind = 2;
ach.ev.a = (int)e["room_enter"]->asIntegerNumber();
}
ach.ev.either = e.contains("either") && e["either"]->isBool() && e["either"]->asBool();
// distinct: 1 = count distinct values of A, 2 = distinct values of B
ach.ev.distinct = 0;
if (e.contains("distinct")) {
String d = e["distinct"]->asString();
ach.ev.distinct = (d == "a") ? 1 : (d == "b") ? 2 : (d == "ego") ? 3 : (d == "a_group") ? 4 : (d == "b_group") ? 5 : 0;
}
if (ach.ev.countAll) {
switch (ach.ev.distinct) {
case 1: ach.ev.count = (int)ach.ev.anyA.size(); break;
case 2: ach.ev.count = (int)ach.ev.anyB.size(); break;
case 4: ach.ev.count = (int)ach.ev.groupsA.size(); break;
case 5: ach.ev.count = (int)ach.ev.groupsB.size(); break;
default: break;
}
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

// ---------------------------------------------------------------------------
// Toast popup: a rounded dark box with a screenshot badge, drawn on the
// in-game overlay. Falls back to the plain text OSD if the overlay has no
// alpha channel.
// ---------------------------------------------------------------------------
struct VmToast {
String title, desc;
int points;
bool hasBadge;
Graphics::Surface badge;
VmToast() : points(0), hasBadge(false) {}
~VmToast() { if (hasBadge) badge.free(); }
};

static Array<VmToast *> s_queue;
static VmToast *s_cur = nullptr;
static Graphics::Surface s_img;
static bool s_imgValid = false;
static uint32 s_start = 0;
static int s_lastY = -100000;
static bool s_overlayOn = false;
static bool s_busy = false;
static uint32 s_freeSince = 0;

void VMAchievements::setBusy(bool busy) {
if (busy) {
s_busy = true;
} else if (s_busy) {
s_busy = false;
s_freeSince = g_system->getMillis();
}
}

static void vmPut(Graphics::Surface &s, int x, int y, uint32 c) {
if (x < 0 || y < 0 || x >= s.w || y >= s.h)
return;
void *p = s.getBasePtr(x, y);
if (s.format.bytesPerPixel == 2)
*(uint16 *)p = (uint16)c;
else
*(uint32 *)p = c;
}

static void vmBlend(Graphics::Surface &s, int x, int y, int r, int g, int b, int a) {
if (a <= 0 || x < 0 || y < 0 || x >= s.w || y >= s.h)
return;
if (a > 255)
a = 255;
uint8 ea, er, eg, eb;
s.format.colorToARGB(s.getPixel(x, y), ea, er, eg, eb);
int oa = a + ea * (255 - a) / 255;
if (oa <= 0)
return;
int den = oa * 255;
int orr = (r * a * 255 + er * ea * (255 - a)) / den;
int og  = (g * a * 255 + eg * ea * (255 - a)) / den;
int ob  = (b * a * 255 + eb * ea * (255 - a)) / den;
vmPut(s, x, y, s.format.ARGBToColor((uint8)oa, (uint8)orr, (uint8)og, (uint8)ob));
}

// Coverage (0..16) of pixel (px,py) by a rounded rectangle, 4x4 subsampling.
static int vmCover(int px, int py, int x0, int y0, int w, int h, int r) {
const int X0 = x0 * 8, Y0 = y0 * 8, X1 = (x0 + w) * 8, Y1 = (y0 + h) * 8, R = r * 8;
int cov = 0;
for (int sy = 0; sy < 4; sy++) {
for (int sx = 0; sx < 4; sx++) {
int X = px * 8 + 1 + sx * 2;
int Y = py * 8 + 1 + sy * 2;
if (X < X0 || X >= X1 || Y < Y0 || Y >= Y1)
continue;
int dx = MAX(MAX(X0 + R - X, X - (X1 - R)), 0);
int dy = MAX(MAX(Y0 + R - Y, Y - (Y1 - R)), 0);
if (dx * dx + dy * dy <= R * R)
cov++;
}
}
return cov;
}

static void vmRoundRect(Graphics::Surface &s, int x0, int y0, int w, int h, int r, int R, int G, int B, int A) {
for (int y = y0; y < y0 + h; y++) {
for (int x = x0; x < x0 + w; x++) {
bool corner = (x < x0 + r || x >= x0 + w - r) && (y < y0 + r || y >= y0 + h - r);
int cov = corner ? vmCover(x, y, x0, y0, w, h, r) : 16;
if (cov > 0)
vmBlend(s, x, y, R, G, B, A * cov / 16);
}
}
}

// Grab a square crop of the current game picture, converted to the overlay format.
static bool vmCaptureBadge(Graphics::Surface &out, int size) {
Graphics::PixelFormat of = g_system->getOverlayFormat();
if (of.aBits() == 0 || (of.bytesPerPixel != 2 && of.bytesPerPixel != 4))
return false;
Graphics::Surface *scr = g_system->lockScreen();
if (!scr)
return false;
bool ok = false;
const int bpp = scr->format.bytesPerPixel;
if (scr->w > 0 && scr->h > 0 && (bpp == 1 || bpp == 2 || bpp == 4)) {
byte pal[256 * 3];
if (bpp == 1)
g_system->getPaletteManager()->grabPalette(pal, 0, 256);
int side = scr->h * 60 / 100;
if (side > scr->w)
side = scr->w;
int sx0 = (scr->w - side) / 2;
int sy0 = scr->h * 5 / 100;
if (sy0 + side > scr->h)
sy0 = scr->h - side;
out.create(size, size, of);
for (int y = 0; y < size; y++) {
for (int x = 0; x < size; x++) {
int px = sx0 + x * side / size;
int py = sy0 + y * side / size;
uint8 r, g, b;
if (bpp == 1) {
byte idx = *(const byte *)scr->getBasePtr(px, py);
r = pal[idx * 3]; g = pal[idx * 3 + 1]; b = pal[idx * 3 + 2];
} else {
scr->format.colorToRGB(scr->getPixel(px, py), r, g, b);
}
vmPut(out, x, y, of.ARGBToColor(255, r, g, b));
}
}
ok = true;
}
g_system->unlockScreen();
return ok;
}

// Draws text into a scratch surface, then blends it onto the banner so the
// glyphs stay fully opaque even though the banner itself has an alpha channel.
static void vmText(Graphics::Surface &dst, const Graphics::Font *f, const String &str, int x, int y, int maxW, int r, int g, int b) {
const Graphics::PixelFormat &fmt = dst.format;
const int fh2 = f->getFontHeight();
Graphics::Surface tmp;
tmp.create(maxW, fh2, fmt);
tmp.fillRect(Rect(0, 0, maxW, fh2), fmt.ARGBToColor(0, 0, 0, 0));
f->drawAlphaString(&tmp, str, 0, 0, maxW, fmt.ARGBToColor(255, (uint8)r, (uint8)g, (uint8)b), Graphics::kTextAlignLeft, 0, true);
for (int yy = 0; yy < fh2; yy++) {
for (int xx = 0; xx < maxW; xx++) {
uint8 a, rr, gg, bb;
fmt.colorToARGB(tmp.getPixel(xx, yy), a, rr, gg, bb);
if (a == 0)
continue;
vmBlend(dst, x + xx, y + yy, r, g, b, a);
}
}
tmp.free();
}

static bool vmRender(VmToast *t) {
Graphics::PixelFormat fmt = g_system->getOverlayFormat();
if (fmt.aBits() == 0 || (fmt.bytesPerPixel != 2 && fmt.bytesPerPixel != 4))
return false;
const Graphics::Font *norm = FontMan.getFontByUsage(Graphics::FontManager::kBigGUIFont);
if (!norm)
norm = FontMan.getFontByUsage(Graphics::FontManager::kLocalizedFont);
if (!norm)
return false;
const int ow = g_system->getOverlayWidth(), oh = g_system->getOverlayHeight();
const Graphics::Font *big = FontMan.getFontByUsage(Graphics::FontManager::kBigGUIFont);
if (!big)
big = norm;

// One wide banner, everything on a single line:
// [badge]  Title   description                      N points
String pts = String::format("%d point%s", t->points, t->points == 1 ? "" : "s");
String desc = t->desc.empty() ? String("Achievement unlocked") : t->desc;
const int fh = big->getFontHeight();
const int pad = MAX(12, fh);
const int gap = MAX(16, fh * 3 / 2);
const int bs = fh * 3 + 8;
const int wTitle = big->getStringWidth(t->title);
int wDesc = norm->getStringWidth(desc);
const int wPts = norm->getStringWidth(pts);
const int maxText = ow * 92 / 100 - (pad * 3 + bs);
int textW = wTitle + gap + wDesc + gap + wPts;
if (textW > maxText) {
wDesc = MAX(40, wDesc - (textW - maxText));
textW = wTitle + gap + wDesc + gap + wPts;
}
const int w = pad + bs + pad + textW + pad;
const int h = bs + pad * 2;

if (s_imgValid) {
s_img.free();
s_imgValid = false;
}
s_img.create(w, h, fmt);
s_imgValid = true;
s_img.fillRect(Rect(0, 0, w, h), fmt.ARGBToColor(0, 0, 0, 0));

const int rad = MAX(8, h / 5);
vmRoundRect(s_img, 0, 0, w, h, rad, 80, 80, 84, 255);
vmRoundRect(s_img, 2, 2, w - 4, h - 4, rad - 2, 26, 26, 28, 255);

// Badge
if (t->hasBadge) {
for (int y = 0; y < bs; y++) {
for (int x = 0; x < bs; x++) {
int cov = vmCover(x, y, 0, 0, bs, bs, 6);
if (cov <= 0)
continue;
uint8 a, r, g, b;
fmt.colorToARGB(t->badge.getPixel(x * t->badge.w / bs, y * t->badge.h / bs), a, r, g, b);
vmBlend(s_img, pad + x, pad + y, r, g, b, 255 * cov / 16);
}
}
} else {
vmRoundRect(s_img, pad, pad, bs, bs, 6, 200, 165, 50, 255);
}

const int cy = h / 2;
const int tx = pad + bs + pad;
vmText(s_img, big, t->title, tx, cy - fh / 2, wTitle, 255, 255, 255);
vmText(s_img, norm, desc, tx + wTitle + gap, cy - norm->getFontHeight() / 2, wDesc, 222, 200, 80);
vmText(s_img, norm, pts, w - pad - wPts, cy - norm->getFontHeight() / 2, wPts, 100, 180, 240);
return true;
}

static void vmFinishToast() {
if (s_overlayOn) {
if (g_system->isOverlayVisible()) {
g_system->clearOverlay();
g_system->hideOverlay();
}
s_overlayOn = false;
}
if (s_imgValid) {
s_img.free();
s_imgValid = false;
}
delete s_cur;
s_cur = nullptr;
}

VMAchievements::~VMAchievements() {
vmFinishToast();
for (uint i = 0; i < s_queue.size(); i++)
delete s_queue[i];
s_queue.clear();
}

// Call once per frame from the engine loop.
void VMAchievements::tick() {
const int IN = 350, HOLD = 4500, OUT = 350;
uint32 now = g_system->getMillis();

if (!s_cur) {
if (s_queue.empty() || g_system->isOverlayVisible())
return;
// Wait until the action (or cutscene) has finished, plus a short pause.
if (s_busy || now - s_freeSince < 700)
return;
s_cur = s_queue.remove_at(0);
if (!vmRender(s_cur)) {
g_system->displayMessageOnOSD(U32String(String::format("Achievement unlocked: %s (%d)", s_cur->title.c_str(), s_cur->points)));
vmFinishToast();
return;
}
s_start = now;
s_lastY = -100000;
g_system->showOverlay(false);
s_overlayOn = true;
}

int el = (int)(now - s_start);
if (el >= IN + HOLD + OUT) {
vmFinishToast();
return;
}

const int ow = g_system->getOverlayWidth();
const int margin = MAX(8, s_img.h / 5);
const int yShown = margin;
const int yHidden = -s_img.h;
int y;
if (el < IN) {
int p = 1000 * el / IN;
int e = 1000 - (1000 - p) * (1000 - p) / 1000;
y = yHidden + (yShown - yHidden) * e / 1000;
} else if (el < IN + HOLD) {
y = yShown;
} else {
int p = 1000 * (el - IN - HOLD) / OUT;
int e = p * p / 1000;
y = yShown + (yHidden - yShown) * e / 1000;
}

if (y != s_lastY) {
s_lastY = y;
int x = MAX(0, (ow - s_img.w) / 2);
int srcY = 0, dstY = y, h2 = s_img.h;
if (y < 0) {
srcY = -y;
dstY = 0;
h2 = s_img.h + y;
}
g_system->clearOverlay();
if (h2 > 0)
g_system->copyRectToOverlay((const byte *)s_img.getBasePtr(0, srcY), s_img.pitch, x, dstY, s_img.w, h2);
}
}

static void vmQueue(const String &title, const String &desc, int points, bool badge) {
VmToast *t = new VmToast();
t->title = title;
t->desc = desc;
t->points = points;
t->hasBadge = badge && vmCaptureBadge(t->badge, 96);
s_queue.push_back(t);
}

static int vmGroup(int v, const Array< Array<int> > &groups) {
for (uint i = 0; i < groups.size(); i++)
for (uint j = 0; j < groups[i].size(); j++)
if (groups[i][j] == v)
return (int)i;
return -1;
}

static bool vmIn(int v, int single, const Array<int> &set) {
if (!set.empty()) {
for (uint i = 0; i < set.size(); i++)
if (set[i] == v)
return true;
return false;
}
return single == -1 || single == v;
}

String VMAchievements::unlock(Ach &a) {
a.unlocked = true;
ConfMan.setBool("vmach_" + a.id, true);
ConfMan.flushToDisk();
logLine(String::format("VMACH: UNLOCKED %s", a.id.c_str()));

vmQueue(a.title, a.desc, a.points, true);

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
int ga = -1, gb = -1;
bool okA = e.groupsA.empty() ? vmIn(a, e.a, e.anyA) : ((ga = vmGroup(a, e.groupsA)) >= 0);
bool okB = e.groupsB.empty() ? vmIn(b, e.b, e.anyB) : ((gb = vmGroup(b, e.groupsB)) >= 0);
bool match = okA && okB;
if (!match && e.either && e.groupsA.empty() && e.groupsB.empty())
match = vmIn(b, e.a, e.anyA) && vmIn(a, e.b, e.anyB);
if (!match)
continue;

bool done = false;
if (e.count <= 1 && !e.distinct) {
done = true;
} else {
String key = "vmach_cnt_" + ach.id;
String saved = ConfMan.hasKey(key) ? ConfMan.get(key) : String();
if (e.distinct) {
int v = (e.distinct == 1) ? a : (e.distinct == 2) ? b : (e.distinct == 3) ? ego : (e.distinct == 4) ? ga : gb;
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
logLine(String::format("VMACH: %s progress %d/%d", ach.id.c_str(), n, e.count));
done = n >= e.count;
if (!done && (e.distinct || e.count <= 10 || n % 10 == 0))
vmQueue(ach.title, String::format("Progress: %d/%d", n, e.count), ach.points, false);
} else {
int n = saved.empty() ? 0 : (int)saved.asUint64();
n++;
ConfMan.set(key, String::format("%d", n));
logLine(String::format("VMACH: %s progress %d/%d", ach.id.c_str(), n, e.count));
done = n >= e.count;
if (!done && (e.distinct || e.count <= 10 || n % 10 == 0))
vmQueue(ach.title, String::format("Progress: %d/%d", n, e.count), ach.points, false);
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
Path lp = ConfMan.getPath("vmach_log");
// Keep what earlier sessions wrote, so nothing is lost between runs.
String old;
{
FSNode node(lp);
if (node.exists()) {
SeekableReadStream *rs = node.createReadStream();
if (rs) {
uint32 sz = rs->size();
if (sz > 0 && sz < 16 * 1024 * 1024) {
char *buf = new char[sz + 1];
uint32 got = rs->read(buf, sz);
buf[got] = 0;
old = String(buf, got);
delete[] buf;
}
delete rs;
}
}
}
DumpFile *f = new DumpFile();
if (f->open(lp, true)) {
s_logFile = f;
if (!old.empty()) {
f->writeString(old);
if (old.lastChar() != '\n')
f->writeByte('\n');
}
} else {
delete f;
}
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

static Array<int> s_visited;
static int s_firstRoom = -1;

String VMAchievements::onRoom(int room) {
String msg;
if (s_firstRoom == -1)
s_firstRoom = room;
{
bool seen = false;
for (uint v = 0; v < s_visited.size(); v++)
if (s_visited[v] == room) seen = true;
if (!seen)
s_visited.push_back(room);
}
for (uint i = 0; i < _list.size(); i++) {
Ach &ach = _list[i];
if (ach.unlocked || !ach.isEvent || ach.ev.kind != 2 || ach.ev.a != room)
continue;
if (!msg.empty())
msg += "\n";
msg += unlock(ach);
}
return msg;
}

String VMAchievements::onPickup(int obj) {
String msg;
for (uint i = 0; i < _list.size(); i++) {
Ach &ach = _list[i];
if (ach.unlocked || !ach.isEvent || ach.ev.kind != 1 || ach.ev.a != obj)
continue;
if (ach.ev.firstRoom != -1 && s_firstRoom != ach.ev.firstRoom)
continue;
if (!ach.ev.forbidRooms.empty()) {
bool bad = false;
for (uint v = 0; v < s_visited.size(); v++)
for (uint w = 0; w < ach.ev.forbidRooms.size(); w++)
if (ach.ev.forbidRooms[w] == s_visited[v]) bad = true;
if (bad)
continue;
}
if (!ach.ev.onlyRooms.empty()) {
bool ok = true;
for (uint v = 0; v < s_visited.size() && ok; v++) {
bool allowed = false;
for (uint w = 0; w < ach.ev.onlyRooms.size(); w++)
if (ach.ev.onlyRooms[w] == s_visited[v]) allowed = true;
if (!allowed) ok = false;
}
if (!ok)
continue;
}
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
