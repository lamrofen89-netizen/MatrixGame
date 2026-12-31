// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
// Modified on 2026-12-30: virtual mouse stick and fire button in robot mode.
#include "Touch.hpp"
#include "MatrixMap.hpp"
#include "MatrixRobot.hpp"
#include "Interface/CInterface.h"
#include "Interface/CIFaceMenu.h"
#include "input.hpp"
#include <algorithm>
#include <cmath>
#include "ButtonIcons.hpp"

namespace Input {
namespace {
using Point = Base::CPoint;
constexpr unsigned MarqueeDelay = 220, OrderDelay = 350, HintDelay = 400;
constexpr float StickRadius = 82.f, KnobRadius = 26.f;
constexpr float StickTravel = StickRadius - KnobRadius;
constexpr float FireRadius = 48.f;
constexpr float AutoFireRadius = 25.f;
constexpr float CursorSpeed = 1.35f; // screen heights per second at full deflection
constexpr float DeadZone = .12f, InnerZone = .6f; // parts of the knob travel
constexpr float AimInnerSpeed = .25f, DriveInnerSpeed = .35f; // speed at the inner zone border
constexpr float DriveThrottleLimit = .85f, DriveTurnLimit = .5f;

bool dialog() { return FLAG(g_MatrixMap->m_Flags, MMFLAG_DIALOG_MODE); }
bool popup() { return FLAG(g_IFaceList->m_IfListFlags, POPUP_MENU_ACTIVE) && g_PopupMenu; }
bool constructor() {
    auto* panel = g_MatrixMap->GetPlayerSide()->m_ConstructPanel;
    return panel && panel->IsActive();
}
bool focus(Point point) {
    g_MatrixMap->m_Cursor.SetPos(point);
    g_IFaceList->UpdatePointerFocus();
    return g_IFaceList->m_InFocus == INTERFACE;
}
void confirmOrder(CMatrixSideUnit& side) {
    side.ApplyPendingOrder();
    // A missed touch ends the command. Mouse users can keep aiming.
    if (IS_PREORDERING_NOSELECT || side.m_CurrentAction == BUILDING_TURRET) side.CancelOrder();
}
float distance(Point a, Point b) { return std::hypot(float(a.x - b.x), float(a.y - b.y)); }

Point screen(CMatrixMapStatic& object) {
    const auto p = g_MatrixMap->m_Camera.ProjectNorm(object.GetGeoCenter());
    if (p.z <= 0 || !(std::abs(p.x) <= 1 && std::abs(p.y) <= 1)) return {-1, -1};
    return {int((p.x + 1) * g_ScreenX * .5f), int((1 - p.y) * g_ScreenY * .5f)};
}

// Only consider objects in the rendered view. Never dereference a remembered
// target until it is matched against the current list of living units.
CMatrixMapStatic* nearPoint(Point p, float radius) {
    CMatrixMapStatic* best = nullptr;
    float closest = radius;
    for (int i = 0; i < CMatrixMapStatic::GetVisObjCnt(); ++i) {
        auto* obj = CMatrixMapStatic::GetVisObj(i);
        if (!obj->IsVisible() || !obj->IsLive()) continue;
        const auto centre = screen(*obj);
        if (centre.x < 0) continue;
        const float d = distance(p, centre);
        if (d < closest) {
            closest = d;
            best = obj;
        }
    }
    return best;
}

}

TouchControls::TouchControls(float scale) : active(scale > 0) {
    if (active) dp = std::clamp(scale, .5f, 5.f);
}

bool TouchControls::inspecting() const noexcept {
    for (const auto& f : fingers)
        if (f.role == Hud && !f.moved && f.age >= HintDelay) return true;
    return false;
}

void TouchControls::syncMode() {
    const bool driving = g_MatrixMap->GetPlayerSide()->IsRobotMode();
    if (pilot != driving) {
        reset();
        pilot = driving;
        if (pilot) {
            cursorX = g_ScreenX * .5f;
            cursorY = g_ScreenY * .5f;
            applyCursor();
        }
    }
}

void TouchControls::reset() {
    if (active) {
        g_IFaceList->HideHint();
        g_MatrixMap->m_Selection.End();
    }
    for (auto& f : fingers) f = {};
    glide = {};
    turn = throttle = aimX = aimY = 0;
    doubleTap = false;
    autoFire = false;
    autoFireReady = false;
}

bool TouchControls::back() {
    if (!active || dialog()) return false;
    reset();
    if (popup()) g_PopupMenu->ResetMenu(true);
    else if (constructor()) g_MatrixMap->GetPlayerSide()->m_ConstructPanel->ResetGroupNClose();
    else if (IS_PREORDERING || g_MatrixMap->GetPlayerSide()->m_CurrentAction == BUILDING_TURRET)
        g_MatrixMap->GetPlayerSide()->CancelOrder();
    else return false; // the regular Escape binding exits the pilot or opens the menu
    return true;
}

bool TouchControls::has(Role role) const noexcept {
    for (const auto& f : fingers)
        if (f.role == role) return true;
    return false;
}

// Aim stick and fire button sit above the robot panel in the lower right corner.
Base::CPoint TouchControls::aimAnchor() const {
    return {g_ScreenX - int(92 * dp), int(g_ScreenY * .53f)};
}

Base::CPoint TouchControls::fireCentre() const {
    const auto aim = aimAnchor();
    return {aim.x - int(115 * dp), aim.y + int(112 * dp)};
}

Base::CPoint TouchControls::winCheatCentre() const {
    return {g_ScreenX - int(55 * dp), int(55 * dp)};
}

Base::CPoint TouchControls::autoFireCentre() const {
    const auto aim = aimAnchor();
    return {aim.x - int(10 * dp), aim.y + int(112 * dp)};
}

// The robot fires at whatever is under the cursor. HUD taps move the game cursor,
// so the virtual mouse position is put back before tracing.
void TouchControls::applyCursor() {
    g_IFaceList->m_InFocus = UNKNOWN;
    g_MatrixMap->m_Cursor.SetPos(Point{int(cursorX), int(cursorY)});
    g_MatrixMap->UpdatePointerTrace();
}

void TouchControls::beginPilot(Finger& f) {
    // Dedicated robot controls take priority over HUD hit-testing.
    if (distance(f.pos, fireCentre()) <= (FireRadius + 10) * dp) {
        if (!has(Fire)) f.role = Fire;
        return;
    }

    if (distance(f.pos, autoFireCentre()) <= (AutoFireRadius + 10) * dp) {
        if (!has(AutoFire)) f.role = AutoFire;
        return;
    }

    bool button = false;
    if (focus(g_IFaceList->TouchPoint(f.pos, dp, &button))) {
        if (has(Hud) || has(Minimap)) return;
        D3DXVECTOR2 point;
        const bool minimap = !button && g_IFaceList->m_FocusedInterface->m_strName == IF_MINI_MAP
                             && g_MatrixMap->m_Minimap.CalcMinimap2World(point);
        f.role = minimap ? Minimap : Hud;
        return;
    }

    applyCursor();
    if (f.pos.x < g_ScreenX / 2) {
        if (f.pos.y > g_ScreenY * .25f && !has(Drive)) f.role = Drive;
    } else if (f.pos.y > g_ScreenY * .15f && !has(Aim)) {
        f.role = Aim;
    }
}

void TouchControls::begin(Finger& f, Finger& other) {
    auto& map = *g_MatrixMap;
    auto& side = *map.GetPlayerSide();
    glide = {};
    lastDrag = f.down;
    if (other.role == Hud || other.role == Minimap ||
        other.role == Consumed || other.role == Marquee) return;

    // Strategic-mode victory cheat button. Independent of robot pilot controls.
    if (!dialog() && !popup() && !constructor() &&
        !side.IsArcadeMode() &&
        distance(f.pos, winCheatCentre()) <= 38 * dp) {
        f.role = WinCheat;
        return;
    }
    if (pilot && !dialog() && !popup() && !constructor())
        return beginPilot(f);
    bool button = false;
    const bool hit = focus(g_IFaceList->TouchPoint(f.pos, dp, &button));
    if (dialog() || popup() || constructor() || hit) {
        if (other.role != Free && other.role != Drive) return;
        D3DXVECTOR2 point;
        const bool minimap = hit && !button && !dialog() && !constructor() && g_IFaceList->m_FocusedInterface->m_strName == IF_MINI_MAP
                             && map.m_Minimap.CalcMinimap2World(point);
        f.role = minimap ? Minimap : Hud;
        return;
    }
    if (other.role != Free) {
        f.role = other.role = Camera;
        other.start = other.pos;
        zoom = 1;
        pitch = yaw = 0;
        return;
    }
    map.UpdatePointerTrace();
    f.role = side.m_CurrentAction == BUILDING_TURRET ? Place : World;
    groundZ = map.m_TraceStopObj == TRACE_STOP_NONE ? map.m_Camera.GetLinkPoint().z : map.m_TraceStopPos.z;
}

void TouchControls::pan(Point from, Point to, std::uint32_t time) {
    auto& camera = g_MatrixMap->m_Camera;
    const auto dt = time - lastDrag;
    if (from == to) {
        if (dt > 45) glide = {};
        return;
    }
    const auto before = camera.GetXYStrategy();
    camera.DragGround(from, to, groundZ);
    // Extrapolate a fast flick for at most 50 dp. Slower positioning drags
    // and a pause before lifting stop exactly where the finger stopped.
    const float span = distance(from, to) / dp;
    const float speed = span / std::max(8u, dt);
    const float extra = std::clamp((speed - .3f) * 45, 0.f, 50.f);
    glide = (camera.GetXYStrategy() - before) * (extra / span);
    lastDrag = time;
}

void TouchControls::transform() {
    const auto& a = fingers[0];
    const auto& b = fingers[1];
    if (!a.moved && !b.moved) return;
    const auto angle = [](Point p, Point q) { return std::atan2(float(q.y - p.y), float(q.x - p.x)); };
    const float start = distance(a.start, b.start), span = distance(a.pos, b.pos);
    if (std::min(start, span) < 12 * dp) return;
    const auto beyond = [](float delta, float threshold) {
        return std::copysign(std::max(0.f, std::abs(delta) - threshold), delta);
    };
    // Measure against the starting pair rather than accumulating jitter as
    // individual SDL motion samples arrive for alternating fingers.
    const float scale = start / (start + beyond(span - start, 5 * dp));
    const float twist = beyond(std::remainder(angle(a.pos, b.pos) - angle(a.start, b.start), 2.f * pi_f), .18f);
    const int dy1 = a.pos.y - a.start.y, dy2 = b.pos.y - b.start.y;
    const float slide = (dy1 > 0) == (dy2 > 0) ? std::copysign(float(std::min(std::abs(dy1), std::abs(dy2))), float(dy1)) : 0;
    const float tilt = -2.f * beyond(slide, 8 * dp) / g_ScreenY;
    g_MatrixMap->m_Camera.TransformView(scale / zoom, yaw - twist, tilt - pitch);
    zoom = scale;
    yaw = twist;
    pitch = tilt;
}

void TouchControls::steer(Finger& f) {
    // Let the base follow a thumb that travels past the circular rim.
    // The knob reaches full speed earlier, leaving room to steer at speed.
    const float radius = StickRadius * dp;
    const float span = distance(f.pos, f.start);
    if (span > radius) {
        f.start.x = f.pos.x + int(std::round((f.start.x - f.pos.x) * radius / span));
        f.start.y = f.pos.y + int(std::round((f.start.y - f.pos.y) * radius / span));
    }
    // Two ring zones: slow and precise near the centre, fast towards the rim.
    float dx = (f.pos.x - f.start.x) / (StickTravel * dp), dy = (f.start.y - f.pos.y) / (StickTravel * dp);
    const float length = std::hypot(dx, dy);
    if (length > 1) {
        dx /= length;
        dy /= length;
    }
    const float tilt = std::min(length, 1.f);
    const float inner = f.role == Drive ? DriveInnerSpeed : AimInnerSpeed;
    float speed = 0;
    if (tilt > InnerZone) speed = inner + (1 - inner) * (tilt - InnerZone) / (1 - InnerZone);
    else if (tilt > DeadZone) speed = inner * (tilt - DeadZone) / (InnerZone - DeadZone);
    const float ux = length > 0 ? dx / std::min(length, 1.f) : 0, uy = length > 0 ? dy / std::min(length, 1.f) : 0;
    if (f.role == Drive) {
        // A thumb pushing forward rarely goes exactly straight; ignore small sideways drift.
        const float side = std::max(0.f, std::abs(ux) - .25f) / .75f;
        turn = std::copysign(side * speed, ux) * DriveTurnLimit;
        throttle = uy * speed * DriveThrottleLimit;
    } else {
        aimX = ux * speed;
        aimY = uy * speed;
    }
}

float TouchControls::strength(EKeyAction action) const noexcept {
    switch (action) {
    case KA_UNIT_FORWARD: return std::max(throttle, 0.f);
    case KA_UNIT_BACKWARD: return std::max(-throttle, 0.f);
    case KA_UNIT_LEFT: return std::max(-turn, 0.f);
    case KA_UNIT_RIGHT: return std::max(turn, 0.f);
    case KA_FIRE: return (autoFire && autoFireReady) || has(Fire);
    default: return 0;
    }
}

void TouchControls::tap(Point p, std::uint32_t time) {
    auto& map = *g_MatrixMap;
    auto& side = *map.GetPlayerSide();
    if (focus(p) || map.IsPaused()) return;
    map.UpdatePointerTrace();
    auto*& target = map.m_TraceStopObj;
    if ((!IS_TRACE_STOP_OBJECT(target) || !target->IsLive()) && !FLAG(g_IFaceList->m_IfListFlags, PREORDER_MOVE | PREORDER_PATROL)) {
        if (auto* object = nearPoint(p, 21 * dp)) {
            target = object;
            map.m_TraceStopPos = object->GetGeoCenter();
        }
    }
    const bool friendly = IS_TRACE_STOP_OBJECT(target) && target->GetSide() == side.m_Id;
    const bool robot = friendly && target->IsLiveRobot();
    const bool twice = doubleTap && time - lastTime < 320 && distance(lastTap, p) < 24 * dp;
    doubleTap = robot && !twice && !IS_PREORDERING;
    lastTime = time;
    lastTap = p;
    if (IS_PREORDERING_NOSELECT) confirmOrder(side);
    else if (robot && twice) side.SelectNearbyRobots(target);
    else if (!side.SelectSingle(target) && side.GetCurGroup()) side.IssueContextOrder();
}

void TouchControls::release(Finger& f, Finger& other, std::uint32_t time) {
    auto& map = *g_MatrixMap;
    auto& side = *map.GetPlayerSide();
    const auto p = f.pos;
    switch (f.role) {
    case Camera:
        if (!pilot && !f.moved && !other.moved && time - f.down < 300 && time - other.down < 300)
            map.m_Camera.ResetAngles();
        other.role = Consumed;
        break;
    case Drive: turn = throttle = 0; break;
    case Aim: aimX = aimY = 0; break;
    case AutoFire: if (!f.moved) autoFire = !autoFire; break;
    case WinCheat:
        if (!f.moved && !side.IsArcadeMode())
            map.RequestCheatWinConfirmation();
        break;
    case Hud: {
        // A held control describes its action. Activate a tap at its original
        // position, even if the finger drifted onto an adjacent small button.
        const bool menu = popup();
        if (menu || (!f.moved && !g_IFaceList->HasHint())) {
            if (focus(g_IFaceList->TouchPoint(menu ? p : f.start, dp))) {
                g_IFaceList->OnMouseLBDown();
                if (f.role == Hud) g_IFaceList->OnMouseLBUp();
            } else if (menu) g_PopupMenu->ResetMenu(true);
        }
        g_IFaceList->HideHint();
        if (!popup()) focus({-1, -1});
        break;
    }
    case Minimap:
        if (!focus(p) || g_IFaceList->m_FocusedInterface->m_strName != IF_MINI_MAP) break;
        if (IS_PREORDERING_NOSELECT) confirmOrder(side);
        else if (!f.moved && time - f.down >= OrderDelay && side.GetCurGroup()) side.IssueContextOrder();
        else map.m_Minimap.ButtonClick(nullptr);
        break;
    case Place:
        if (!focus(p) && side.m_CurrentAction == BUILDING_TURRET) {
            map.UpdatePointerTrace();
            confirmOrder(side);
        }
        break;
    case Marquee:
        // The finger owns the selection even when released over a HUD panel.
        side.FinishSelection(isKeyPressed(KA_SHIFT));
        break;
    case World:
        if (!f.moved && (time - f.down < MarqueeDelay || IS_PREORDERING)) tap(p, time);
        break;
    default: break;
    }
    f.role = Free;
}

void TouchControls::contact(const Event& e) {
    if (!active) g_IFaceList->HideHint();
    active = true;
    syncMode();
    const bool down = e.kind == Event::FingerDown;
    const Point p{std::clamp(e.x, 0, g_ScreenX - 1), std::clamp(e.y, 0, g_ScreenY - 1)};
    const auto matches = [&](const Finger& f) { return f.role != Free && f.id == e.finger && f.device == e.device; };
    if (down && (matches(fingers[0]) || matches(fingers[1]) || matches(fingers[2]))) return;
    for (int i = 0; i != 3; ++i) {
        auto& f = fingers[i];
        auto& other = fingers[i == 0 ? 1 : 0];
        if (down) {
            if (f.role != Free || (i == 2 && !pilot)) continue;
            dp = std::isfinite(e.value) ? std::clamp(e.value, .5f, 5.f) : 1.f;
            f = {Consumed, e.device, e.finger, p, p, e.timestamp};
            begin(f, other);
            return;
        }
        if (!matches(f)) continue;
        const auto previous = f.moved ? f.pos : f.start;
        f.pos = p;
        f.age = e.timestamp - f.down;
        if (!f.moved && distance(p, f.start) >= 7 * dp) {
            f.moved = true;
            if (f.role == World) {
                if (f.age >= MarqueeDelay && !IS_PREORDERING) {
                    g_MatrixMap->m_Selection.Begin(f.start);
                    f.role = Marquee;
                } else f.role = Pan;
            }
        }
        switch (f.role) {
        case Pan: pan(previous, p, e.timestamp); break;
        case Camera: transform(); break;
        case Drive:
        case Aim: steer(f); break;
        case Place:
        case Marquee:
            g_MatrixMap->m_Cursor.SetPos(p);
            if (f.role == Marquee) g_MatrixMap->m_Selection.Update(p);
            break;
        case Minimap:
            if (f.moved && !IS_PREORDERING) {
                g_MatrixMap->m_Cursor.SetPos(p);
                g_MatrixMap->m_Minimap.ButtonClick(nullptr);
            }
            break;
        case Hud:
            if (popup()) focus(p);
            else if (f.moved) g_IFaceList->HideHint();
            break;
        default: break;
        }
        if (e.kind == Event::FingerUp) release(f, other, e.timestamp);
        return;
    }
}

void TouchControls::update(int elapsedMs) {
    syncMode();
    if (D3DXVec2LengthSq(&glide) > .0001f && fingers[0].role == Free && fingers[1].role == Free) {
        if (dialog() || constructor() || popup()) glide = {};
        else {
            const float remaining = std::exp(-float(elapsedMs) / 50.f);
            g_MatrixMap->m_Camera.PanBy(glide * (1 - remaining));
            glide *= remaining;
        }
    }
    for (auto& f : fingers) {
        if (dialog() && f.role != Hud && f.role != Free) { reset(); return; }
        if (f.role != Free) f.age += std::uint32_t(elapsedMs);
    }
    autoFireReady = false;

    if (pilot && !dialog() && !popup() && !has(Hud) && !has(Minimap)) {
        const float dt = std::min(elapsedMs, 50) / 1000.f;
        const float speed = CursorSpeed * g_ScreenY * dt;
        cursorX = std::clamp(cursorX + aimX * speed, 0.f, float(g_ScreenX - 1));
        cursorY = std::clamp(cursorY - aimY * speed, 0.f, float(g_ScreenY - 1));
        applyCursor();

        // Auto-fire only when a hostile target is inside weapon range.
        if (autoFire && g_MatrixMap->IsTraceNonPlayerObj()) {
            auto* robot = static_cast<CMatrixRobotAI*>(
                g_MatrixMap->GetPlayerSide()->GetArcadedObject());
            const D3DXVECTOR3 targetPos = g_MatrixMap->m_TraceStopPos;
            autoFireReady = robot->CheckFireDist(targetPos);
        }
    }
}

void TouchControls::draw() const {
    if (dialog() || popup() || constructor()) return;
    const auto ring = [this](Point p, float inner, float outer, DWORD color, float arc = 1.f) {
        constexpr int segments = 40;
        const int steps = int(std::ceil(segments * arc));
        D3DXVECTOR4 vertices[2 * (segments + 1)];
        for (int i = 0; i <= steps; ++i) {
            const float a = 2 * pi_f * std::min(float(i) / segments, arc);
            const float x = dp * std::sin(a), y = -dp * std::cos(a);
            vertices[2*i] = {p.x + x * inner, p.y + y * inner, 0, 1};
            vertices[2*i+1] = {p.x + x * outer, p.y + y * outer, 0, 1};
        }
        Matrix::Render::overlayStrip(vertices, 2 * (steps + 1), color);
    };
    const Finger* stick = nullptr;
    const Finger* aim = nullptr;
    for (const auto& f : fingers) {
        if (f.role == Drive) stick = &f;
        if (f.role == Aim) aim = &f;
        if ((f.role == World || f.role == Minimap) && f.age >= 65 && !f.moved && !IS_PREORDERING) {
            const auto delay = f.role == World ? MarqueeDelay : OrderDelay;
            const float progress = std::min(float(f.age) / delay, 1.f);
            ring(f.start, 22, 26, 0xaa051b24);
            ring(f.start, 23, 25, progress < 1 ? 0xf083eafa : 0xffffce4d, progress);
        }
    }
    // Victory cheat button is available in strategic mode, not only while piloting.
    if (!g_MatrixMap->GetPlayerSide()->IsArcadeMode()) {
        const Point win = winCheatCentre();
        ButtonIcons::draw(ButtonIcons::Icon::Victory, win.x, win.y, 28, dp, false);
    }

    if (!pilot) return;
    const auto joystick = [&](const Finger* finger, Point idle) {
        const Point anchor = finger ? finger->start : idle;
        // The knob follows the thumb, not the shaped speed.
        Point knob = anchor;
        if (finger) {
            const float dx = float(finger->pos.x - anchor.x), dy = float(finger->pos.y - anchor.y);
            const float scale = std::min(1.f, StickTravel * dp / std::max(1.f, std::hypot(dx, dy)));
            knob = {anchor.x + int(dx * scale), anchor.y + int(dy * scale)};
        }
        const float border = InnerZone * StickTravel;
        ring(anchor, 0, StickRadius, finger ? 0x6605222c : 0x3605222c);
        ring(anchor, StickRadius - 2, StickRadius, finger ? 0xca71ddee : 0x8071ddee);
        ring(anchor, 0, border, 0x2471ddee);                          // precise zone
        ring(anchor, border, StickRadius - 2, 0x12ffffff);            // fast zone
        ring(anchor, border - 1, border, 0x5071ddee);
        ring(knob, 0, KnobRadius, finger ? 0xb8308494 : 0x66308494);
        ring(knob, KnobRadius - 2, KnobRadius, finger ? 0xffc7fbff : 0x80c7fbff);
    };
    joystick(stick, {int(g_ScreenX * .26f), int(g_ScreenY * .63f)});
    joystick(aim, aimAnchor());

    const Point fire = fireCentre();
    ButtonIcons::draw(ButtonIcons::Icon::Attack, fire.x, fire.y, FireRadius, dp, has(Fire) || (autoFire && autoFireReady));
    const Point automatic = autoFireCentre();
    ButtonIcons::draw(ButtonIcons::Icon::AutoFire, automatic.x, automatic.y, AutoFireRadius, dp, autoFire);

    // The crosshair is always visible; the interface picks its colour from the target.
    if (g_IFaceList->m_InFocus != INTERFACE) g_MatrixMap->m_Cursor.Draw();
}
}
