#include "core/config.hpp"
#include "core/geometry.hpp"
#include "core/state.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "FAIL at line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

void test_detect_quadrant() {
    using namespace wsk::core;
    const Rect r{100, 200, 500, 600}; // mid = (300, 400)

    CHECK(detect_quadrant(r, Point{100, 200}) == Corner::TopLeft);
    CHECK(detect_quadrant(r, Point{299, 399}) == Corner::TopLeft);
    CHECK(detect_quadrant(r, Point{300, 200}) == Corner::TopRight);
    CHECK(detect_quadrant(r, Point{499, 399}) == Corner::TopRight);
    CHECK(detect_quadrant(r, Point{100, 400}) == Corner::BottomLeft);
    CHECK(detect_quadrant(r, Point{299, 599}) == Corner::BottomLeft);
    CHECK(detect_quadrant(r, Point{300, 400}) == Corner::BottomRight);
    CHECK(detect_quadrant(r, Point{500, 600}) == Corner::BottomRight);
}

void test_drag_rect() {
    using namespace wsk::core;
    const Rect start{100, 100, 500, 400};
    const Rect moved = compute_drag_rect(start, Point{200, 200}, Point{250, 170});
    CHECK(moved == (Rect{150, 70, 550, 370}));

    // Тот же размер окна — тот же результат, что и без него
    CHECK(compute_drag_rect(start, Point{200, 200}, Point{250, 170}, Size{400, 300}) == moved);

    // Окно сменило размер на мониторе с другим DPI: центр окна сохраняет смещение от курсора при любом размере,
    // иначе Windows отдаёт окно обратно прежнему монитору и оно прыгает между двумя DPI
    const Rect grown = compute_drag_rect(start, Point{200, 200}, Point{250, 170}, Size{600, 450});
    CHECK(grown == (Rect{50, -5, 650, 445}));
    const Rect shrunk = compute_drag_rect(start, Point{200, 200}, Point{250, 170}, Size{200, 150});
    CHECK(shrunk == (Rect{250, 145, 450, 295}));
}

void test_snap_to_edges() {
    using namespace wsk::core;
    const Rect work{0, 0, 1920, 1040};
    // Невидимые рамки Windows 10/11: слева, справа и снизу по 7 px, сверху 0
    const Rect margins{7, 0, 7, 7};

    // Видимый левый край в 10 px от края экрана прилипает к нему
    CHECK(snap_to_edges(Rect{3, 50, 803, 650}, margins, work, 16) == (Rect{-7, 50, 793, 650}));
    // Дальше порога — не трогаем
    CHECK(snap_to_edges(Rect{100, 100, 900, 700}, margins, work, 16) == (Rect{100, 100, 900, 700}));
    // Правый и нижний края с учётом рамок
    CHECK(snap_to_edges(Rect{1130, 400, 1930, 1050}, margins, work, 16) == (Rect{1127, 397, 1927, 1047}));
    // Верхний край, рамки сверху нет
    CHECK(snap_to_edges(Rect{500, 12, 1300, 612}, margins, work, 16) == (Rect{500, 0, 1300, 600}));
    // distance 0 прилипает только при точном совпадении
    CHECK(snap_to_edges(Rect{3, 50, 803, 650}, margins, work, 0) == (Rect{3, 50, 803, 650}));

    // Ключ конфига: по умолчанию 16, 0 выключает, мусор откатывается к умолчанию
    CHECK(Config{}.snap_distance_px == 16);
    CHECK(parse_ini("[behavior]\nsnap_distance_px = 0\n").snap_distance_px == 0);
    CHECK(parse_ini("[behavior]\nsnap_distance_px = abc\n").snap_distance_px == 16);
}

void test_resize_rect_all_corners_and_clamp() {
    using namespace wsk::core;
    const Rect start{100, 100, 500, 400}; // 400x300
    const Size min_sz{160, 100};

    // TopLeft: тянем вверх-влево (расширение)
    const Rect tl_expand =
        compute_resize_rect(start, Corner::TopLeft, Point{150, 150}, Point{110, 120}, min_sz);
    CHECK(tl_expand == (Rect{60, 70, 500, 400}));

    // TopLeft: сильное сжатие — правый и нижний край должны остаться на месте
    const Rect tl_clamp =
        compute_resize_rect(start, Corner::TopLeft, Point{150, 150}, Point{900, 900}, min_sz);
    CHECK(tl_clamp == (Rect{340, 300, 500, 400}));
    CHECK(tl_clamp.width() == 160);
    CHECK(tl_clamp.height() == 100);

    // TopRight: сжатие за минимум
    const Rect tr_clamp =
        compute_resize_rect(start, Corner::TopRight, Point{450, 150}, Point{0, 900}, min_sz);
    CHECK(tr_clamp == (Rect{100, 300, 260, 400}));

    // BottomLeft: расширение вниз-влево
    const Rect bl_expand =
        compute_resize_rect(start, Corner::BottomLeft, Point{150, 350}, Point{120, 410}, min_sz);
    CHECK(bl_expand == (Rect{70, 100, 500, 460}));

    // BottomRight: сжатие за минимум
    const Rect br_clamp =
        compute_resize_rect(start, Corner::BottomRight, Point{450, 350}, Point{0, 0}, min_sz);
    CHECK(br_clamp == (Rect{100, 100, 260, 200}));
}

void test_unmaximize_rect() {
    using namespace wsk::core;
    const Rect normal{50, 50, 850, 650}; // 800x600
    const Rect work{0, 0, 1920, 1040};

    // Центр экрана
    const Rect center = compute_unmaximize_rect(normal, work, Point{960, 100});
    CHECK(center.width() == 800);
    CHECK(center.height() == 600);
    CHECK(center.left == 560);

    // Левый край — не вылезает за work.left
    const Rect left_edge = compute_unmaximize_rect(normal, work, Point{10, 10});
    CHECK(left_edge.left >= work.left);
    CHECK(left_edge.top >= work.top);

    // Правый край — не вылезает за work.right
    const Rect right_edge = compute_unmaximize_rect(normal, work, Point{1910, 100});
    CHECK(right_edge.right <= work.right);
}

void test_config_parse_and_roundtrip() {
    using namespace wsk::core;

    const std::string sample =
        "# comment\r\n"
        "[general]\r\n"
        "modifier = lalt\r\n"
        "enabled = false\r\n"
        "\r\n"
        "[behavior]\r\n"
        "bring_to_front = false\r\n"
        "unmaximize_on_drag = true\r\n"
        "ignore_fullscreen = false\r\n"
        "drag_threshold_px = 6\r\n"
        "\r\n"
        "[blacklist]\r\n"
        "processes = game.exe, OBS64.exe\r\n"
        "classes = CustomOverlay,  SplashWnd \r\n";

    const Config cfg = parse_ini(sample);
    CHECK(cfg.modifier == Modifier::LeftAlt);
    CHECK(cfg.enabled == false);
    CHECK(cfg.bring_to_front == false);
    CHECK(cfg.unmaximize_on_drag == true);
    CHECK(cfg.ignore_fullscreen == false);
    CHECK(cfg.drag_threshold_px == 6);
    CHECK(cfg.blacklist_processes.size() == 2);
    CHECK(is_in_list_case_insensitive(cfg.blacklist_processes, "obs64.exe"));
    CHECK(!is_in_list_case_insensitive(cfg.blacklist_processes, "notepad.exe"));
    CHECK(cfg.blacklist_classes.size() == 2);

    const Config roundtrip = parse_ini(serialize_ini(cfg));
    CHECK(roundtrip == cfg);

    // Невалидные значения откатываются к дефолтам
    const Config invalid = parse_ini("[general]\nmodifier = bogus\nenabled = maybe\n[behavior]\ndrag_threshold_px = -5\n");
    CHECK(invalid.modifier == Modifier::Win);
    CHECK(invalid.enabled == true);
    CHECK(invalid.drag_threshold_px == 0);

    // UTF-8 BOM в начале файла не прячет первую секцию
    const Config bom = parse_ini("\xEF\xBB\xBF[general]\nmodifier = alt\nenabled = false\n");
    CHECK(bom.modifier == Modifier::Alt);
    CHECK(bom.enabled == false);
}

void test_state_machine() {
    using namespace wsk::core;
    StateMachine sm;

    // Без зажатого Win клик не перехватывается
    CHECK(!sm.on_mouse_down(MouseButton::Left, true, Modifier::Win).try_start_drag);

    // Одиночное нажатие и отпускание LWin не перехватывается (меню «Пуск» работает штатно)
    const KeyAction plain_down = sm.on_key(kVkLWin, true);
    CHECK(!plain_down.swallow);
    CHECK(plain_down.mask_and_release_vk == 0);
    const KeyAction plain_up = sm.on_key(kVkLWin, false);
    CHECK(!plain_up.swallow);
    CHECK(plain_up.mask_and_release_vk == 0);

    // Нажатие LWin не поглощается
    const KeyAction win_down = sm.on_key(kVkLWin, true);
    CHECK(!win_down.swallow);
    CHECK(sm.is_modifier_pressed(Modifier::Win));

    // Когда утилита на паузе (enabled=false), захвата нет
    CHECK(!sm.on_mouse_down(MouseButton::Left, false, Modifier::Win).try_start_drag);

    // Старт drag при активной утилите
    CHECK(sm.on_mouse_down(MouseButton::Left, true, Modifier::Win).try_start_drag);
    sm.start_drag(42, Point{200, 200}, Rect{100, 100, 500, 400}, false, Modifier::Win);
    CHECK(sm.mode() == Mode::Dragging);

    // Автоповтор LWin во время drag поглощается
    const KeyAction win_repeat = sm.on_key(kVkLWin, true);
    CHECK(win_repeat.swallow);
    CHECK(win_repeat.mask_and_release_vk == 0);

    // Отпускание Win во время перетаскивания не прерывает операцию и маскирует меню «Пуск»
    const KeyAction win_up = sm.on_key(kVkLWin, false);
    CHECK(!win_up.cancel_operation);
    CHECK(win_up.swallow);
    CHECK(win_up.mask_and_release_vk == kVkLWin);
    CHECK(sm.mode() == Mode::Dragging);

    // Пересчёт координат во время drag
    const auto moved = sm.compute_target_rect(Point{230, 240});
    CHECK(moved.has_value());
    CHECK(*moved == (Rect{130, 140, 530, 440}));

    // Отпускание ПКМ во время drag не завершает drag
    CHECK(!sm.on_mouse_up(MouseButton::Right).finished);
    CHECK(sm.mode() == Mode::Dragging);

    // Отпускание ЛКМ завершает drag и поглощается
    const MouseUpAction up = sm.on_mouse_up(MouseButton::Left);
    CHECK(up.swallow);
    CHECK(up.finished);
    CHECK(sm.mode() == Mode::Idle);

    // Ресайз с Alt, Esc отменяет операцию
    sm.on_key(kVkLMenu, true);
    CHECK(sm.on_mouse_down(MouseButton::Right, true, Modifier::Alt).try_start_resize);
    sm.start_resize(
        99, Point{450, 350}, Rect{100, 100, 500, 400}, Corner::BottomRight, Size{160, 100}, Modifier::Alt);
    CHECK(sm.mode() == Mode::Resizing);

    const KeyAction esc = sm.on_key(kVkEscape, true);
    CHECK(esc.swallow);
    CHECK(esc.cancel_operation);
    CHECK(sm.mode() == Mode::Idle);

    // Отпускание ПКМ после Esc поглощается, иначе окно покажет контекстное меню
    const MouseUpAction up_after_esc = sm.on_mouse_up(MouseButton::Right);
    CHECK(up_after_esc.swallow);
    CHECK(!up_after_esc.finished);
    CHECK(!up_after_esc.replay_click);
    CHECK(!sm.on_mouse_up(MouseButton::Right).swallow);

    // Отпускание Alt маскируется, иначе фокус уйдёт в строку меню окна
    const KeyAction alt_up = sm.on_key(kVkLMenu, false);
    CHECK(alt_up.swallow);
    CHECK(alt_up.mask_and_release_vk == kVkLMenu);

    // Обычный Alt без захвата не трогаем
    sm.on_key(kVkLMenu, true);
    const KeyAction plain_alt_up = sm.on_key(kVkLMenu, false);
    CHECK(!plain_alt_up.swallow);
    CHECK(plain_alt_up.mask_and_release_vk == 0);
}

void test_state_machine_second_button_and_lost_release() {
    using namespace wsk::core;
    StateMachine sm;
    sm.on_key(kVkLWin, true);

    // ПКМ во время drag не доходит до окна: поглощаются и нажатие, и отпускание
    CHECK(sm.on_mouse_down(MouseButton::Left, true, Modifier::Win).try_start_drag);
    sm.start_drag(42, Point{200, 200}, Rect{100, 100, 500, 400}, false, Modifier::Win);
    const MouseDownAction second = sm.on_mouse_down(MouseButton::Right, true, Modifier::Win);
    CHECK(second.swallow);
    CHECK(!second.try_start_resize);

    // ЛКМ завершает drag, а поздний ПКМ-up всё равно поглощается
    CHECK(sm.on_mouse_up(MouseButton::Left).finished);
    const MouseUpAction late_right = sm.on_mouse_up(MouseButton::Right);
    CHECK(late_right.swallow);
    CHECK(!late_right.finished);

    // Если отпускание потерялось (Esc, затем up ушёл на защищённый рабочий стол),
    // следующее обычное нажатие сбрасывает флаг и его отпускание проходит в окно
    CHECK(sm.on_mouse_down(MouseButton::Left, true, Modifier::Win).try_start_drag);
    sm.start_drag(42, Point{200, 200}, Rect{100, 100, 500, 400}, false, Modifier::Win);
    sm.on_key(kVkEscape, true);
    sm.sync_modifiers(false, false, false, false);
    CHECK(!sm.on_mouse_down(MouseButton::Left, true, Modifier::Win).swallow);
    CHECK(!sm.on_mouse_up(MouseButton::Left).swallow);

    // Отпускание Win потерялось при поглощённом Win (Win+L после перетаскивания). Хук синхронизирует
    // модификаторы перед нажатием, и следующее нажатие Win с отпусканием проходят штатно
    sm.on_key(kVkLWin, true);
    CHECK(sm.on_mouse_down(MouseButton::Left, true, Modifier::Win).try_start_drag);
    sm.start_drag(42, Point{200, 200}, Rect{100, 100, 500, 400}, false, Modifier::Win);
    sm.on_mouse_up(MouseButton::Left);
    sm.sync_modifiers(false, false, false, false);
    CHECK(!sm.on_key(kVkLWin, true).swallow);
    const KeyAction after_lost = sm.on_key(kVkLWin, false);
    CHECK(!after_lost.swallow);
    CHECK(after_lost.mask_and_release_vk == 0);
}

void test_state_machine_threshold_and_sync() {
    using namespace wsk::core;
    StateMachine sm;

    // Синхронизация модификаторов (сброс залипшего Win после UAC/Win+L)
    sm.on_key(kVkLWin, true);
    CHECK(sm.is_modifier_pressed(Modifier::Win));
    sm.sync_modifiers(false, false, false, false);
    CHECK(!sm.is_modifier_pressed(Modifier::Win));

    // Порог drag_threshold_px = 5: короткий клик без сдвига должен переиграться
    sm.sync_modifiers(true, false, false, false);
    sm.start_pending(MouseButton::Left, 77, Point{100, 100}, 5);
    CHECK(sm.mode() == Mode::PendingDrag);
    CHECK(!sm.on_mouse_move(Point{103, 104}).activate_drag);

    const MouseUpAction short_click = sm.on_mouse_up(MouseButton::Left);
    CHECK(short_click.swallow);
    CHECK(!short_click.finished);
    CHECK(short_click.replay_click);
    CHECK(sm.mode() == Mode::Idle);

    // Сдвиг >= порога активирует ресайз
    sm.start_pending(MouseButton::Right, 88, Point{200, 200}, 5);
    CHECK(sm.mode() == Mode::PendingResize);
    const MouseMoveAction crossed = sm.on_mouse_move(Point{205, 200});
    CHECK(crossed.activate_resize);
    CHECK(!crossed.activate_drag);
}

} // namespace

int main() {
    test_detect_quadrant();
    test_drag_rect();
    test_snap_to_edges();
    test_resize_rect_all_corners_and_clamp();
    test_unmaximize_rect();
    test_config_parse_and_roundtrip();
    test_state_machine();
    test_state_machine_threshold_and_sync();
    test_state_machine_second_button_and_lost_release();

    if (g_failures > 0) {
        std::cerr << g_failures << " test assertion(s) failed.\n";
        return EXIT_FAILURE;
    }

    std::cout << "All core tests passed.\n";
    return EXIT_SUCCESS;
}
