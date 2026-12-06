// Cozy House (raylib, C++): оригинальная мини-игра в стиле "уютный дом + жутковатая героиня".
// Вся графика собрана из примитивов, ассеты нужны только шрифт.
#include "raylib.h"
#include "raymath.h"
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>

#if defined(__ANDROID__)
  #define FONT_PATH "font.ttf"
#else
  #define FONT_PATH "assets/font.ttf"
#endif

// ---------- шейдер: простой направленный свет, дёшево для Mali-G76 ----------
#if defined(__ANDROID__)
static const char* VS =
"#version 100\n"
"attribute vec3 vertexPosition;\nattribute vec3 vertexNormal;\n"
"uniform mat4 mvp;\nuniform mat4 matNormal;\nvarying vec3 vN;\n"
"void main(){ vN=normalize(vec3(matNormal*vec4(vertexNormal,0.0))); gl_Position=mvp*vec4(vertexPosition,1.0); }\n";
static const char* FS =
"#version 100\nprecision mediump float;\nvarying vec3 vN;\n"
"uniform vec4 colDiffuse;\nuniform float ambient;\nuniform float warm;\n"
"void main(){ vec3 n=normalize(vN);\n"
" float d1=max(dot(n,normalize(vec3(-0.4,0.8,0.5))),0.0);\n"
" float d2=max(dot(n,normalize(vec3(0.6,0.3,-0.7))),0.0);\n"
" vec3 l=vec3(ambient)+vec3(0.55,0.55,0.6)*d1+vec3(1.0,0.8,0.6)*warm*0.35*d2;\n"
" gl_FragColor=vec4(colDiffuse.rgb*l,colDiffuse.a); }\n";
#else
static const char* VS =
"#version 330\n"
"in vec3 vertexPosition;\nin vec3 vertexNormal;\n"
"uniform mat4 mvp;\nuniform mat4 matNormal;\nout vec3 vN;\n"
"void main(){ vN=normalize(vec3(matNormal*vec4(vertexNormal,0.0))); gl_Position=mvp*vec4(vertexPosition,1.0); }\n";
static const char* FS =
"#version 330\nin vec3 vN;\nout vec4 finalColor;\n"
"uniform vec4 colDiffuse;\nuniform float ambient;\nuniform float warm;\n"
"void main(){ vec3 n=normalize(vN);\n"
" float d1=max(dot(n,normalize(vec3(-0.4,0.8,0.5))),0.0);\n"
" float d2=max(dot(n,normalize(vec3(0.6,0.3,-0.7))),0.0);\n"
" vec3 l=vec3(ambient)+vec3(0.55,0.55,0.6)*d1+vec3(1.0,0.8,0.6)*warm*0.35*d2;\n"
" finalColor=vec4(colDiffuse.rgb*l,colDiffuse.a); }\n";
#endif

// ---------- диалоги ----------
struct Choice { std::string text; int next; int dTrust; };   // next < 0 = закрыть
struct Node { std::string speaker = "Люми"; std::string text; std::vector<Choice> choices; };
enum { N_START, N_WHERE, N_REST, N_EXIT, N_HUB, N_ABOUT, N_HOWLONG, N_TEA, N_KNOW, N_BYE, N_NOTE };
static int trust = 0;

static Node MakeNode(int id)
{
    Node n;
    switch (id) {
    case N_START: n.text = "О, ты проснулся! Я Люми. Не бойся, дом безопасный. Пока ты внутри.";
        n.choices = {{"Где я?", N_WHERE, 0}, {"Привет, Люми", N_HUB, 1}}; break;
    case N_WHERE: n.text = "Дома. Тёплый, уютный, только твой. Остальное неважно.";
        n.choices = {{"Остальное?", N_REST, 0}, {"Ладно", N_HUB, 0}}; break;
    case N_REST: n.text = "Снаружи ничего интересного. Давай не будем о ней.";
        n.choices = {{"Я хочу выйти", N_EXIT, -1}, {"Хорошо", N_HUB, 0}}; break;
    case N_EXIT: n.text = "Дверь? Ха-ха, ты смешной. Там только стена. Хочешь чаю?";
        n.choices = {{"Хочу", N_TEA, 0}, {"Не смешно", N_BYE, -1}}; break;
    case N_HUB: n.text = trust >= 2 ? "Мне так хорошо с тобой. Чем займёмся?" : "Чем займёмся?";
        n.choices = {{"Расскажи о себе", N_ABOUT, 0}, {"Сделай чаю", N_TEA, 0}, {"Мне пора", N_BYE, 0}}; break;
    case N_ABOUT: n.text = "Я приглядываю за домом: включаю свет, грею чай, слушаю. А ты первый, кто остался так надолго.";
        n.choices = {{"Сколько я здесь?", N_HOWLONG, 0}, {"Понятно", N_HUB, 0}}; break;
    case N_HOWLONG: n.text = "Какая разница? Часы я убрала. Они только расстраивают.";
        n.choices = {{"...", N_HUB, 0}}; break;
    case N_TEA: n.text = "Держи! Без сахара, как ты любишь.";
        n.choices = {{"Откуда ты знаешь?", N_KNOW, 0}, {"Спасибо", N_HUB, 1}}; break;
    case N_KNOW: n.text = "Я очень наблюдательная.";
        n.choices = {{"Ладно...", N_HUB, 0}}; break;
    case N_BYE: n.text = trust < 0 ? "Хорошо. Иди. Но дверь ты всё равно не найдёшь." : "Приходи ещё. Я никуда не денусь.";
        n.choices = {{"Уйти", -1, 0}}; break;
    default: n.speaker = "Записка"; n.text = "«Не открывай шкаф.»\nКакой шкаф?";
        n.choices = {{"Закрыть", -1, 0}}; break;
    }
    return n;
}

// ---------- состояние ----------
static Shader gShader; static int locAmb, locWarm;
static Model mCube, mSphere, mCyl;
static Font gFont;
static bool lampOn = false, tvOn = false;
static Vector3 pPos = {-2.f, 0.f, -1.f}; static float pYaw = 0.73f, pPitch = 0.f;
static const Vector3 lumiPos = {0.5f, 0.f, 1.8f};
static float lumiYaw = PI, lumiHeadYaw = 0.f, lumiHeadPitch = 0.f;
static bool dlgOpen = false; static Node dlg;
static int moveId = -1, lookId = -1; static Vector2 moveStart, moveCur, lookLast;
static int target = -1;   // 0 лампа, 1 ТВ, 2 записка, 3 Люми

static Color Col(float r, float g, float b) { return Color{(unsigned char)(r * 255), (unsigned char)(g * 255), (unsigned char)(b * 255), 255}; }
static float Wrap180(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

// Рисуем примитив с матрицей родителя. Цилиндр raylib стоит на y=0, поэтому сдвигаем.
static void Part(Model& m, Vector3 pos, Vector3 sc, Color c, Matrix parent, float rotZ = 0.f)
{
    if (&m == &mCyl) pos.y -= sc.y * 0.5f;
    Matrix local = MatrixMultiply(MatrixMultiply(MatrixScale(sc.x, sc.y, sc.z), MatrixRotateZ(rotZ)), MatrixTranslate(pos.x, pos.y, pos.z));
    m.transform = MatrixMultiply(local, parent);
    DrawModel(m, Vector3{0, 0, 0}, 1.0f, c);
}
static void Box(Vector3 p, Vector3 s, Color c) { Part(mCube, p, s, c, MatrixIdentity()); }

static void DrawRoom()
{
    Color wall = Col(.96f, .88f, .84f), wood = Col(.62f, .45f, .34f);
    Box({0, -.05f, 0}, {8, .1f, 6}, wood);
    Box({0, 3.05f, 0}, {8, .1f, 6}, Col(.98f, .95f, .93f));
    Box({0, 1.5f, 3.05f}, {8.2f, 3, .1f}, wall);
    Box({0, 1.5f, -3.05f}, {8.2f, 3, .1f}, wall);
    Box({-4.05f, 1.5f, 0}, {.1f, 3, 6}, wall);
    Box({4.05f, 1.5f, 0}, {.1f, 3, 6}, wall);
    Box({-1.5f, 1.7f, 2.98f}, {2, 1.2f, .05f}, Col(1.f, 1.f, 1.f));   // окно
    Part(mCyl, {0, .01f, -.5f}, {3, .01f, 3}, Col(.75f, .45f, .55f), MatrixIdentity()); // ковёр

    Box({3, .3f, 1.8f}, {1.6f, .6f, 2.2f}, Col(.5f, .35f, .3f));                       // кровать
    Box({3, .68f, 1.8f}, {1.5f, .2f, 2.1f}, Col(.95f, .75f, .85f));
    Box({3, .85f, 2.55f}, {.9f, .15f, .4f}, Col(1, 1, 1));

    Box({0, .75f, .6f}, {1.4f, .08f, .9f}, wood);                                      // стол
    for (float sx : {-.6f, .6f}) for (float sz : {-.35f, .35f}) Box({sx, .36f, .6f + sz}, {.08f, .72f, .08f}, wood);
    Box({.3f, .81f, .6f}, {.3f, .02f, .2f}, Col(1, 1, 1));                             // записка

    Box({-2.8f, .25f, -2.2f}, {2.2f, .5f, .9f}, Col(.45f, .55f, .75f));                // диван
    Box({-2.8f, .7f, -2.6f}, {2.2f, .6f, .2f}, Col(.4f, .5f, .7f));
    Box({-3.2f, 1.f, 2.8f}, {1.4f, 2.f, .4f}, wood);                                   // полка

    Box({3.7f, .3f, -1.f}, {.5f, .6f, 1.6f}, wood);                                    // ТВ
    Box({3.9f, 1.3f, -1.f}, {.08f, .8f, 1.4f}, tvOn ? Col(.5f, .75f, 1.f) : Col(.05f, .05f, .08f));

    Part(mCyl, {-3.5f, .75f, 2.2f}, {.06f, 1.5f, .06f}, Col(.3f, .3f, .3f), MatrixIdentity());   // торшер
    Part(mCyl, {-3.5f, 1.6f, 2.2f}, {.35f, .3f, .35f}, lampOn ? Col(1.f, .95f, .6f) : Col(.8f, .72f, .55f), MatrixIdentity());
}

static void DrawLumi()
{
    Color skin = Col(1.f, .87f, .78f), hair = Col(.25f, .45f, .85f), sweater = Col(.95f, .8f, .85f);
    Color skirt = Col(.3f, .3f, .45f), shoe = Col(.15f, .12f, .18f), eye = Col(.55f, .3f, .85f), rose = Col(.9f, .3f, .5f);
    Matrix R = MatrixMultiply(MatrixRotateY(lumiYaw), MatrixTranslate(lumiPos.x, lumiPos.y, lumiPos.z));
    for (float s : {-1.f, 1.f}) {
        Part(mCyl, {s * .09f, .38f, 0}, {.12f, .76f, .12f}, skin, R);
        Part(mSphere, {s * .09f, .05f, .04f}, {.13f, .09f, .2f}, shoe, R);
        Part(mSphere, {s * .2f, 1.03f, 0}, {.09f, .46f, .09f}, sweater, R, s * 0.14f);
        Part(mSphere, {s * .235f, .8f, 0}, {.07f, .07f, .07f}, skin, R);
    }
    Part(mCyl, {0, .78f, 0}, {.4f, .24f, .4f}, skirt, R);
    Part(mSphere, {0, 1.05f, 0}, {.3f, .44f, .2f}, sweater, R);

    Matrix H = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixRotateX(-lumiHeadPitch), MatrixRotateY(lumiHeadYaw)),
                                             MatrixTranslate(0, 1.35f, 0)), R);
    bool blink = fmodf((float)GetTime(), 4.f) < 0.12f;
    float eh = blink ? .007f : .07f;
    Part(mSphere, {0, .14f, 0}, {.26f, .28f, .26f}, skin, H);
    Part(mSphere, {0, .16f, -.03f}, {.30f, .32f, .29f}, hair, H);
    Part(mSphere, {0, .25f, .07f}, {.27f, .12f, .14f}, hair, H);
    Part(mSphere, {0, .07f, .125f}, {.04f, .015f, .02f}, rose, H);
    for (float s : {-1.f, 1.f}) {
        Part(mSphere, {s * .17f, .06f, -.02f}, {.1f, .22f, .1f}, hair, H);
        Part(mSphere, {s * .06f, .31f, .05f}, {.07f, .045f, .03f}, rose, H);
        Part(mSphere, {s * .055f, .14f, .12f}, {.05f, eh, .03f}, eye, H);
    }
    Part(mSphere, {0, .31f, .05f}, {.03f, .03f, .03f}, rose, H);
}

// ---------- ввод / логика ----------
struct Ptr { int id; Vector2 pos; };
static std::vector<Ptr> GetPtrs()
{
    std::vector<Ptr> v;
#if defined(__ANDROID__)
    int n = GetTouchPointCount();
    for (int i = 0; i < n; i++) v.push_back({GetTouchPointId(i), GetTouchPosition(i)});
#else
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) v.push_back({100, GetMousePosition()});
#endif
    return v;
}

static Rectangle ChoiceRect(int i, int n, float W, float H, float u)
{
    float pw = W * 0.84f - 24 * u, w = pw / n;
    return Rectangle{W * 0.08f + 12 * u + i * w + 4 * u, H - 20 * u - 76 * u, w - 8 * u, 64 * u};
}

static void Interact()
{
    if (target == 0) lampOn = !lampOn;
    else if (target == 1) tvOn = !tvOn;
    else if (target == 2) { dlg = MakeNode(N_NOTE); dlgOpen = true; }
    else if (target == 3) { dlg = MakeNode(N_START); dlgOpen = true; }
}

static void Pick(int i)
{
    Choice c = dlg.choices[i];
    trust += c.dTrust;
    if (c.next < 0) dlgOpen = false; else dlg = MakeNode(c.next);
}

static void Collide()
{
    struct B { float x0, x1, z0, z1; };
    static const B boxes[] = {{2.2f, 3.8f, .7f, 2.9f}, {-.7f, .7f, .15f, 1.05f}, {-3.9f, -1.7f, -3.f, -1.75f},
                              {-3.9f, -2.5f, 2.6f, 3.f}, {3.45f, 3.95f, -1.8f, -.2f}, {-3.6f, -3.4f, 2.1f, 2.3f}};
    const float r = 0.3f;
    pPos.x = Clamp(pPos.x, -4.f + r, 4.f - r);
    pPos.z = Clamp(pPos.z, -3.f + r, 3.f - r);
    for (const B& b : boxes) {
        float cx = Clamp(pPos.x, b.x0, b.x1), cz = Clamp(pPos.z, b.z0, b.z1);
        float dx = pPos.x - cx, dz = pPos.z - cz, d = sqrtf(dx * dx + dz * dz);
        if (d < r) { if (d > 1e-4f) { pPos.x += dx / d * (r - d); pPos.z += dz / d * (r - d); } else pPos.x += r; }
    }
    float dx = pPos.x - lumiPos.x, dz = pPos.z - lumiPos.z, d = sqrtf(dx * dx + dz * dz);
    if (d < 0.65f && d > 1e-4f) { pPos.x = lumiPos.x + dx / d * 0.65f; pPos.z = lumiPos.z + dz / d * 0.65f; }
}

static void Update(float dt)
{
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), u = H / 720.f;
    std::vector<Ptr> ptrs = GetPtrs();
    static std::vector<int> prev;
    Rectangle useBtn = {W - 320 * u, H - 150 * u, 280 * u, 100 * u};

    for (const Ptr& p : ptrs) {
        if (std::find(prev.begin(), prev.end(), p.id) != prev.end()) continue;   // не новое касание
        if (dlgOpen) {
            int n = (int)dlg.choices.size();
            for (int i = 0; i < n; i++)
                if (CheckCollisionPointRec(p.pos, ChoiceRect(i, n, W, H, u))) { Pick(i); break; }
        } else if (target >= 0 && CheckCollisionPointRec(p.pos, useBtn)) {
            Interact();
        } else if (p.pos.x < W * 0.5f) {
            if (moveId < 0) { moveId = p.id; moveStart = p.pos; moveCur = p.pos; }
        } else if (lookId < 0) { lookId = p.id; lookLast = p.pos; }
    }
    bool hasMove = false, hasLook = false;
    for (const Ptr& p : ptrs) {
        if (p.id == moveId) { hasMove = true; moveCur = p.pos; }
        if (p.id == lookId) { hasLook = true; pYaw -= (p.pos.x - lookLast.x) * 0.004f; pPitch -= (p.pos.y - lookLast.y) * 0.004f; lookLast = p.pos; }
    }
    if (!hasMove) moveId = -1;
    if (!hasLook) lookId = -1;
    prev.clear(); for (const Ptr& p : ptrs) prev.push_back(p.id);

    if (dlgOpen) { moveId = lookId = -1; target = -1; }
    else {
        Vector2 mv = {0, 0};
        if (moveId >= 0) { mv = Vector2{(moveCur.x - moveStart.x) / (H * .12f), (moveCur.y - moveStart.y) / (H * .12f)};
                           float l = Vector2Length(mv); if (l > 1) mv = Vector2Scale(mv, 1 / l); mv.y = -mv.y; }
        if (IsKeyDown(KEY_W)) mv.y += 1; if (IsKeyDown(KEY_S)) mv.y -= 1;
        if (IsKeyDown(KEY_D)) mv.x += 1; if (IsKeyDown(KEY_A)) mv.x -= 1;
        if (IsKeyDown(KEY_LEFT)) pYaw += 1.8f * dt; if (IsKeyDown(KEY_RIGHT)) pYaw -= 1.8f * dt;
        if (IsKeyDown(KEY_UP)) pPitch += 1.2f * dt; if (IsKeyDown(KEY_DOWN)) pPitch -= 1.2f * dt;
        pPitch = Clamp(pPitch, -1.3f, 1.3f);
        Vector3 f = {sinf(pYaw), 0, cosf(pYaw)}, r = {-cosf(pYaw), 0, sinf(pYaw)};
        pPos.x += (f.x * mv.y + r.x * mv.x) * 2.6f * dt;
        pPos.z += (f.z * mv.y + r.z * mv.x) * 2.6f * dt;
        Collide();

        Vector3 eye = {pPos.x, 1.6f, pPos.z};
        Vector3 fwd = {cosf(pPitch) * sinf(pYaw), sinf(pPitch), cosf(pPitch) * cosf(pYaw)};
        Vector3 items[4] = {{-3.5f, 1.5f, 2.2f}, {3.9f, 1.3f, -1.f}, {.3f, .82f, .6f}, {lumiPos.x, 1.2f, lumiPos.z}};
        target = -1; float best = 0.9f;
        for (int i = 0; i < 4; i++) {
            Vector3 d = Vector3Subtract(items[i], eye); float dist = Vector3Length(d);
            if (dist > 3.2f || dist < 1e-3f) continue;
            float dp = Vector3DotProduct(Vector3Scale(d, 1 / dist), fwd);
            if (dp > best) { best = dp; target = i; }
        }
        if (IsKeyPressed(KEY_E)) Interact();
    }

    // Люми поворачивается и смотрит на игрока
    float dx = pPos.x - lumiPos.x, dz = pPos.z - lumiPos.z, dist = sqrtf(dx * dx + dz * dz);
    float want = atan2f(dx, dz);
    if (dist < 5.f) lumiYaw += Wrap180(want - lumiYaw) * fminf(1.f, 2.5f * dt);
    float rel = Wrap180(want - lumiYaw), pitchT = 0;
    if (fabsf(rel) > 1.3f || dist > 6.f) rel = 0; else pitchT = Clamp(atan2f(1.6f - 1.55f, dist), -.5f, .5f);
    lumiHeadYaw += (rel - lumiHeadYaw) * fminf(1.f, 6.f * dt);
    lumiHeadPitch += (pitchT - lumiHeadPitch) * fminf(1.f, 6.f * dt);
}

// ---------- интерфейс ----------
static void Text(const std::string& s, float x, float y, float size, Color c) { DrawTextEx(gFont, s.c_str(), Vector2{x, y}, size, 1, c); }

static std::vector<std::string> WrapText(const std::string& s, float size, float maxW)
{
    std::vector<std::string> lines; std::string line, word;
    auto flushWord = [&]() {
        if (word.empty()) return;
        std::string t = line.empty() ? word : line + " " + word;
        if (!line.empty() && MeasureTextEx(gFont, t.c_str(), size, 1).x > maxW) { lines.push_back(line); line = word; }
        else line = t;
        word.clear();
    };
    for (char ch : s) {
        if (ch == ' ') flushWord();
        else if (ch == '\n') { flushWord(); lines.push_back(line); line.clear(); }
        else word += ch;
    }
    flushWord(); if (!line.empty()) lines.push_back(line);
    return lines;
}

static void DrawUI()
{
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), u = H / 720.f;
    DrawCircleV(Vector2{W / 2, H / 2}, 3 * u, Fade(WHITE, .8f));
    if (moveId >= 0) { DrawCircleV(moveStart, H * .12f, Fade(WHITE, .12f)); DrawCircleV(moveCur, 28 * u, Fade(WHITE, .35f)); }

    if (!dlgOpen && target >= 0) {
        const char* names[4] = {"Торшер", "Телевизор", "Прочитать записку", "Поговорить с Люми"};
        Text(names[target], W / 2 - 150 * u, H / 2 + 60 * u, 28 * u, WHITE);
        Rectangle b = {W - 320 * u, H - 150 * u, 280 * u, 100 * u};
        DrawRectangleRounded(b, .25f, 8, Fade(Col(.35f, .2f, .5f), .92f));
        Text("Действие", b.x + 60 * u, b.y + 32 * u, 30 * u, WHITE);
    }
    if (dlgOpen) {
        Rectangle p = {W * .08f, H - 300 * u, W * .84f, 280 * u};
        DrawRectangleRounded(p, .06f, 8, Fade(Col(.08f, .06f, .12f), .9f));
        Text(dlg.speaker, p.x + 24 * u, p.y + 14 * u, 30 * u, Col(1.f, .7f, .9f));
        float y = p.y + 58 * u;
        for (const std::string& l : WrapText(dlg.text, 28 * u, p.width - 48 * u)) { Text(l, p.x + 24 * u, y, 28 * u, WHITE); y += 34 * u; }
        int n = (int)dlg.choices.size();
        for (int i = 0; i < n; i++) {
            Rectangle r = ChoiceRect(i, n, W, H, u);
            DrawRectangleRounded(r, .25f, 8, Fade(Col(.35f, .2f, .5f), .95f));
            Text(dlg.choices[i].text, r.x + 16 * u, r.y + 16 * u, 26 * u, WHITE);
        }
    }
}

int main(void)
{
#if defined(__ANDROID__)
    InitWindow(0, 0, "Cozy House");
#else
    InitWindow(1280, 720, "Cozy House");
#endif
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    std::vector<int> cps;
    for (int c = 32; c < 127; c++) cps.push_back(c);
    for (int c = 0x410; c <= 0x44F; c++) cps.push_back(c);
    for (int c : {0x401, 0x451, 0xAB, 0xBB, 0x2014, 0x2026}) cps.push_back(c);
    gFont = LoadFontEx(FONT_PATH, 48, cps.data(), (int)cps.size());
    SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);

    gShader = LoadShaderFromMemory(VS, FS);
    locAmb = GetShaderLocation(gShader, "ambient");
    locWarm = GetShaderLocation(gShader, "warm");
    mCube = LoadModelFromMesh(GenMeshCube(1, 1, 1));
    mSphere = LoadModelFromMesh(GenMeshSphere(0.5f, 10, 10));
    mCyl = LoadModelFromMesh(GenMeshCylinder(0.5f, 1.0f, 14));
    mCube.materials[0].shader = gShader; mSphere.materials[0].shader = gShader; mCyl.materials[0].shader = gShader;

    Camera3D cam = {};
    cam.up = Vector3{0, 1, 0}; cam.fovy = 70; cam.projection = CAMERA_PERSPECTIVE;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime(); if (dt > 0.1f) dt = 0.1f;
        Update(dt);

        cam.position = Vector3{pPos.x, 1.6f, pPos.z};
        cam.target = Vector3Add(cam.position, Vector3{cosf(pPitch) * sinf(pYaw), sinf(pPitch), cosf(pPitch) * cosf(pYaw)});

        float amb = lampOn ? 0.55f : 0.32f, warm = lampOn ? 1.f : 0.25f;
        SetShaderValue(gShader, locAmb, &amb, SHADER_UNIFORM_FLOAT);
        SetShaderValue(gShader, locWarm, &warm, SHADER_UNIFORM_FLOAT);

        BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(cam);
        DrawRoom();
        DrawLumi();
        EndMode3D();
        DrawUI();
        EndDrawing();
    }
    CloseWindow();
    return 0;
}
