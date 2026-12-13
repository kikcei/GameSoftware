#pragma once

#include "GameUi.h"
#include <algorithm>
#include <cmath>
#include <string>

// A presentation-only front door. No save, world simulation or gameplay input lives here.
class TitleScreen
{
public:

    enum class Command
    {
        None,
        Start,
        Exit,
        Resume,
        Home,
        SaveExit
    };
    enum class Input
    {
        Up,
        Down,
        Left,
        Right,
        Confirm,
        Back
    };

    bool Active() const
    {
        return active;
    }

    void Dismiss()
    {
        active = false;
        error.clear();
        InvalidatePointer();
    }

    void OpenPause()
    {
        Open(true);
    }

    void OpenHome()
    {
        Open(false);
    }

    void ShowSaveError()
    {
        error = "저장하지 못했습니다. 현재 여정은 유지됩니다.";
        InvalidatePointer();
    }

    void InvalidatePointer()
    {
        painted = false;
        lastMouseX = lastMouseY = -1;
    }

    void Update(float dt)
    {
        if (std::isfinite(dt) && dt > 0)
        {
            time = std::fmod(time + (std::min)(dt, .05f), 4096.f);
        }
    }

    Command Key(Input input)
    {
        if (!active || !painted)
        {
            return Command::None;
        }
        if (controls)
        {
            if (input == Input::Back || input == Input::Confirm)
            {
                controls = false;
                painted = false;
            }
            else if (input == Input::Left || input == Input::Up)
            {
                page = (page + 2) % 3;
            }
            else if (input == Input::Right || input == Input::Down)
            {
                page = (page + 1) % 3;
            }
            return Command::None;
        }
        if (input == Input::Up)
        {
            selected = (selected + MenuCount() - 1) % MenuCount();
        }
        else if (input == Input::Down)
        {
            selected = (selected + 1) % MenuCount();
        }
        else if (input == Input::Back)
        {
            if (paused)
            {
                return Command::Resume;
            }
            selected = 2;
        }
        else if (input == Input::Confirm)
        {
            return Activate();
        }
        return Command::None;
    }

    void Hover(float x, float y, int width, int height)
    {
        if (!painted)
        {
            return;
        }
        if (std::abs(x - lastMouseX) < .25f && std::abs(y - lastMouseY) < .25f)
        {
            return;
        }
        lastMouseX = x;
        lastMouseY = y;
        if (!Map(x, y, width, height) || controls)
        {
            return;
        }
        for (int i = 0; i < MenuCount(); ++i)
        {
            if (Button(i).Contains(x, y))
            {
                selected = i;
            }
        }
    }

    Command Click(float x, float y, int width, int height, bool right)
    {
        if (!Map(x, y, width, height))
        {
            return Command::None;
        }
        if (right)
        {
            if (controls)
            {
                controls = false;
                painted = false;
            }
            return Command::None;
        }
        if (controls)
        {
            if (Rect{504, 617, 272, 54}.Contains(x, y))
            {
                controls = false;
                painted = false;
            }
            else if (Rect{181, 617, 110, 54}.Contains(x, y))
            {
                page = (page + 2) % 3;
            }
            else if (Rect{989, 617, 110, 54}.Contains(x, y))
            {
                page = (page + 1) % 3;
            }
            return Command::None;
        }
        for (int i = 0; i < MenuCount(); ++i)
        {
            if (Button(i).Contains(x, y))
            {
                selected = i;
                return Activate();
            }
        }
        return Command::None;
    }

    void Draw(Renderer& r, int width, int height)
    {
        painted = false;
        r.Begin();
        r.canvasTransform = {};
        r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height),
               Color(.025f, .035f, .045f));
        if (width < 480 || height < 300)
        {
            r.FinishScene();
            GameUi::Text(r, 16, height * .5f, "창을 넓히면 여정을 시작할 수 있습니다.",
                         GameUi::Paper(), width - 32.f, .8f);
            r.Flush();
            return;
        }
        paintedWidth = width;
        paintedHeight = height;
        scale = (std::min)(width / 1280.f, height / 800.f);
        ox = (std::max)(0.f, (width - 1280 * scale) * .5f);
        oy = (std::max)(0.f, (height - 800 * scale) * .5f);
        r.canvasTransform = {ox, oy, scale};
        DrawLandscape(r);
        r.FinishScene();
        r.canvasTransform = {};
        const Color border(.025f, .035f, .045f);
        r.Rect(0, 0, static_cast<float>(width), oy, border);
        r.Rect(0, oy + 800 * scale, static_cast<float>(width), oy, border);
        r.Rect(0, oy, ox, 800 * scale, border);
        r.Rect(ox + 1280 * scale, oy, ox, 800 * scale, border);
        r.canvasTransform = {ox, oy, scale};
        if (controls)
        {
            DrawControls(r);
        }
        else
        {
            DrawMenu(r);
        }
        if (!error.empty())
        {
            r.Rect(170, 710, 940, 66, Color(.16f, .065f, .04f, .98f));
            GameUi::Text(r, 190, 737, error, GameUi::Paper(), 900, .85f);
            GameUi::Text(r, 190, 762, "저장 공간·권한을 확인한 뒤 재시도하거나 여정을 계속하세요.",
                         GameUi::Gold(), 900, .75f);
        }
        r.Flush();
        r.canvasTransform = {};
        painted = true;
    }

private:

    struct Rect
    {
        float x, y, w, h;

        bool Contains(float px, float py) const
        {
            return px >= x && py >= y && px < x + w && py < y + h;
        }
    };

    bool active = true, controls = false, painted = false, paused = false, continuing = false;
    std::string error;
    int selected = 0, page = 0, paintedWidth = 0, paintedHeight = 0;
    float time = 0, scale = 1, ox = 0, oy = 0, lastMouseX = -1, lastMouseY = -1;

    void Open(bool pause)
    {
        active = true;
        paused = pause;
        continuing = true;
        controls = false;
        selected = page = 0;
        error.clear();
        InvalidatePointer();
    }

    int MenuCount() const
    {
        return paused ? 4 : 3;
    }

    Rect Button(int i) const
    {
        return {868, (paused ? 321.f : 354.f) + i * (paused ? 76.f : 82.f), 300,
                paused ? 58.f : 62.f};
    }

    bool Map(float& x, float& y, int width, int height) const
    {
        if (!active || !painted || width != paintedWidth || height != paintedHeight ||
            !std::isfinite(x) || !std::isfinite(y))
        {
            return false;
        }
        x = (x - ox) / scale;
        y = (y - oy) / scale;
        return x >= 0 && x < 1280 && y >= 0 && y < 800;
    }

    Command Activate()
    {
        if (paused)
        {
            if (selected == 0)
            {
                return Command::Resume;
            }
            if (selected == 2)
            {
                return Command::Home;
            }
            if (selected == 3)
            {
                return Command::SaveExit;
            }
        }
        else if (selected == 0)
        {
            return Command::Start;
        }
        else if (selected == 2)
        {
            return Command::Exit;
        }
        controls = true;
        page = 0;
        painted = false;
        return Command::None;
    }

    void Tree(Renderer& r, float x, float y, float size, Color tint, float phase) const
    {
        const float sway = std::sin(time * .7f + phase) * 2 * size;
        r.Line({x, y}, {x + sway, y - 83 * size}, 7 * size, tint);
        for (int i = 0; i < 3; ++i)
        {
            const float top = y - (115 - i * 29) * size, bottom = top + 67 * size;
            const float half = (27 + i * 8) * size;
            r.Triangle({x + sway, top}, {x - half, bottom}, {x + half, bottom}, tint);
        }
    }

    static void Cottage(Renderer& r, float x, float y, float s)
    {
        r.Quad({x - 27 * s, y - 12 * s}, {x, y + 3 * s}, {x, y - 35 * s}, {x - 27 * s, y - 50 * s},
               Color(.25f, .27f, .25f));
        r.Quad({x, y + 3 * s}, {x + 28 * s, y - 12 * s}, {x + 28 * s, y - 50 * s}, {x, y - 35 * s},
               Color(.15f, .21f, .22f));
        r.Quad({x - 35 * s, y - 51 * s}, {x - 3 * s, y - 68 * s}, {x + 36 * s, y - 48 * s},
               {x + 3 * s, y - 29 * s}, Color(.24f, .32f, .31f));
        r.Rect(x - 18 * s, y - 38 * s, 9 * s, 13 * s, Color(.97f, .66f, .30f, 1, 1.5f));
        r.Line({x - 14 * s, y - 38 * s}, {x - 14 * s, y - 25 * s}, s, Color(.30f, .23f, .16f));
    }

    void DrawLandscape(Renderer& r) const
    {
        for (int i = 0; i < 48; ++i)
        {
            const float t = i / 47.f;
            r.Rect(0, i * 17.f, 1280, 18, Color(.07f + .26f * t, .13f + .12f * t, .18f + .06f * t));
        }
        for (int i = 5; i >= 0; --i)
        {
            r.Ellipse(718, 255, 77.f + i * 23, 77.f + i * 23,
                      Color(.95f, .58f, .25f, i ? .025f : .85f));
        }
        r.Quad({0, 380}, {230, 253}, {520, 415}, {0, 540}, Color(.16f, .27f, .29f));
        r.Quad({360, 425}, {689, 303}, {1030, 421}, {1280, 601}, Color(.13f, .25f, .27f));
        r.Quad({0, 462}, {360, 370}, {842, 530}, {0, 800}, Color(.10f, .21f, .22f));
        r.Quad({480, 495}, {1000, 390}, {1280, 480}, {1280, 800}, Color(.09f, .19f, .20f));
        for (int i = 0; i < 27; ++i)
        {
            Tree(r, 24.f + i * 48, 446.f + (i * 19 % 55), .50f + (i % 4) * .08f,
                 Color(.075f, .17f, .18f), i * .7f);
        }
        r.Quad({0, 584}, {432, 473}, {1280, 618}, {1280, 800}, Color(.065f, .135f, .14f));
        r.Quad({0, 584}, {1280, 618}, {1280, 800}, {0, 800}, Color(.055f, .12f, .13f));
        r.Quad({690, 484}, {704, 489}, {652, 584}, {632, 583}, Color(.42f, .39f, .28f));
        r.Quad({632, 583}, {652, 584}, {617, 677}, {559, 677}, Color(.35f, .33f, .24f));
        r.Quad({559, 677}, {617, 677}, {530, 800}, {360, 800}, Color(.28f, .28f, .22f));
        Cottage(r, 660, 485, .75f);
        Cottage(r, 734, 470, .63f);
        Cottage(r, 755, 523, .90f);
        for (int i = 0; i < 4; ++i)
        {
            const float x = 651 - i * 28.f, y = 548 + i * 43.f;
            r.Line({x, y}, {x, y - 21}, 3, Color(.25f, .20f, .13f));
            r.Ellipse(x, y - 24, 4, 5, Color(1, .70f, .32f, 1, 2));
            r.Ellipse(x, y - 24, 19, 16, Color(.94f, .58f, .24f, .045f));
        }
        for (int i = 0; i < 9; ++i)
        {
            Tree(r, i < 6 ? -30.f + i * 80 : 1150.f + (i - 6) * 76, 825.f - (i % 3) * 39,
                 1.7f + (i % 3) * .25f, Color(.025f, .075f, .085f), i);
        }
        r.Ellipse(564, 710, 48, 13, Color(.015f, .025f, .035f, .6f));
        r.Line({550, 687}, {544, 717}, 9, Color(.035f, .055f, .065f));
        r.Line({573, 686}, {578, 717}, 9, Color(.035f, .055f, .065f));
        r.Triangle({559, 599}, {524, 694}, {599, 684}, Color(.085f, .14f, .15f));
        r.Triangle({559, 599}, {559, 689}, {599, 684}, Color(.045f, .095f, .11f));
        r.Ellipse(559, 597, 13, 16, Color(.04f, .075f, .085f));
        r.Line({576, 627}, {610, 646}, 7, Color(.13f, .18f, .17f));
        r.Line({614, 607}, {614, 716}, 4, Color(.28f, .22f, .15f));
        const float pulse = .8f + .2f * std::sin(time * 2);
        r.Ellipse(614, 612, 31, 30, Color(.95f, .62f, .25f, .045f * pulse));
        r.Rect(609, 607, 10, 13, Color(1, .71f, .35f, 1, 2 * pulse));
        for (int i = 0; i < 18; ++i)
        {
            const float phase = time * .24f + i * 2.17f;
            const float x = 275.f + (i * 47 % 470) + std::sin(phase) * 13;
            const float y = 484.f + (i * 31 % 220) + std::cos(phase * .7f) * 12;
            r.Ellipse(x, y, 1.5f, 1.5f, Color(.90f, .79f, .44f, .25f + .15f * std::sin(phase)));
        }
        // A quiet dark edge keeps the menu readable without covering the painted world.
        for (int i = 0; i < 16; ++i)
        {
            r.Rect(810 + i * 30.f, 0, 31, 800, Color(.015f, .03f, .04f, .05f + i * .018f));
        }
    }

    void DrawMenu(Renderer& r) const
    {
        using namespace GameUi;
        Text(r, 94, 88, "THE UNWRITTEN WORLD", Sage(), 630, .8f);
        Text(r, 90, 162, "기록되지 않은", Paper(), 710, 2.6f);
        Text(r, 88, 247, "세계", Paper(), 430, 3.5f);
        r.Line({96, 279}, {166, 279}, 1, Gold());
        Diamond(r, 181, 279, 4, Gold());
        Text(r, 198, 286, "잿빛 숲", Gold(), 220, 1.05f);
        Text(r, 94, 325, "발자취가 남고, 사람들은 기억하는 곳.", Muted(), 650, .90f);
        Panel(r, 842, paused ? 245.f : 283.f, 352, paused ? 440.f : 357.f, Color(.38f, .42f, .34f));
        Text(r, 870, paused ? 286.f : 321.f, paused ? "잠시 쉬어가는 길" : "모닥불 너머로", Sage(),
             292, .9f);
        static const char* labels[] = {"게임 시작하기", "조작법", "나가기"};
        static const Glyph glyphs[] = {Glyph::Compass, Glyph::Book, Glyph::Home};
        static const char* pauseLabels[] = {"계속하기", "조작법", "표지로 돌아가기",
                                            "저장 후 종료"};
        static const Glyph pauseGlyphs[] = {Glyph::Compass, Glyph::Book, Glyph::Home, Glyph::Home};
        for (int i = 0; i < MenuCount(); ++i)
        {
            const auto b = Button(i);
            const bool focus = i == selected;
            const auto tint = focus ? Paper() : Muted();
            r.Rect(b.x, b.y, b.w, b.h,
                   focus ? Color(.21f, .26f, .23f, .96f) : Color(.06f, .095f, .10f, .9f));
            r.Line({b.x, b.y + b.h}, {b.x + b.w, b.y + b.h}, 1,
                   focus ? Gold() : Color(.22f, .29f, .27f));
            if (focus)
            {
                r.Rect(b.x, b.y, 3, b.h, Sage());
                Diamond(r, b.x + b.w - 17, b.y + 31, 4, Gold());
            }
            Icon(r, paused ? pauseGlyphs[i] : glyphs[i], b.x + 29, b.y + 31, 12,
                 focus ? Sage() : Gold());
            Text(r, b.x + 56, b.y + 38, paused ? pauseLabels[i] : labels[i], tint, b.w - 85, 1.0f);
        }
        Text(r, 868, paused ? 654.f : 674.f,
             paused       ? "일시정지 중에는 월드 시간이 멈춥니다."
             : continuing ? "게임 시작하기로 현재 여정을 계속합니다."
                          : "저장된 여정이 있다면 이어서 시작합니다.",
             Muted(), 332, .67f);
        Text(r, 94, 754, "숲의 길은 오늘도, 다음 마을로 이어진다.", Muted(), 650, .75f);
        Text(r, 841, 754, "↑↓ / W S 선택 · Enter 확인 · 마우스 클릭", Muted(), 370, .68f);
    }

    void DrawControls(Renderer& r) const
    {
        using namespace GameUi;
        r.Rect(0, 0, 1280, 800, Color(.015f, .025f, .03f, .77f));
        Panel(r, 145, 111, 990, 592, Sage());
        Text(r, 181, 166, "조작법", Paper(), 600, 1.6f);
        static const char* headings[] = {"발걸음과 전투", "탐험과 사람들", "여행 수첩"};
        Text(r, 181, 211, headings[page], Sage(), 690, 1.0f);
        Text(r, 997, 166, std::to_string(page + 1) + " / 3", Gold(), 110, .9f);

        struct Hint
        {
            const char* key;
            const char* text;
        };

        static const Hint hints[3][6] = {{{"W A S D", "화면 방향으로 이동"},
                                          {"Shift", "달리기"},
                                          {"자동 / 4 · 5", "자동 공격·습득 / 4 영약 / 5 거점 휴식"},
                                          {"Space", "잔향 도약"},
                                          {"F", "공명 파열"},
                                          {"Z · X · V", "공명탄 · 보호막 · 생명 환원 (학습 후)"}},
                                         {{"E", "대화 · 채집 · 화물 회수와 인계"},
                                          {"R", "광장으로 귀환"},
                                          {"T", "순찰대 · 호송 · 수습 지원"},
                                          {"O", "원정 지도 · 야영지"},
                                          {"Y", "살아있는 세계 현황"},
                                          {"N · M", "미니맵 · 마을 지도"}},
                                         {{"I · K", "소지품 · 스킬"},
                                          {"L · P", "의뢰 수첩 · 보스 공략"},
                                          {"C · B", "제작 · 거래"},
                                          {"H / 6", "게임 도움말 / 최근 원정 귀환 요약"},
                                          {"마우스 / ↑↓ · Enter", "HUD 클릭·설명 / 메뉴 선택·실행"},
                                          {"Esc", "메뉴 닫기 · 일시정지 / 계속하기"}}};
        for (int i = 0; i < 6; ++i)
        {
            const float x = 181 + (i / 3) * 462.f, y = 256 + (i % 3) * 99.f;
            r.Rect(x, y, 424, 77, Color(.065f, .10f, .11f, .95f));
            Text(r, x + 16, y + 27, hints[page][i].key, Gold(), 390, .88f);
            Text(r, x + 16, y + 57, hints[page][i].text, Paper(), 394, .78f);
        }
        const Rect back{504, 617, 272, 54};
        r.Rect(back.x, back.y, back.w, back.h, Color(.18f, .26f, .23f));
        Text(r, 596, 651, "돌아가기", Paper(), 160, .95f);
        Text(r, 192, 651, "← 이전", Gold(), 110, .85f);
        Text(r, 1000, 651, "다음 →", Gold(), 110, .85f);
        Text(r, 181, 687, "← → 페이지 · Enter / Esc 돌아가기 · 마우스 클릭", Muted(), 840, .7f);
    }
};
