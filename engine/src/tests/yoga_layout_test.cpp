#include "runtime/function/ui/layout/yoga_surfaces.h"

#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

}  // namespace

int main() {
  using namespace Blunder;

  {
    std::vector<YogaSpec> specs(3);
    specs[0].width = 100.0f;
    specs[0].height = 40.0f;
    specs[0].direction = YogaDirection::row;
    specs[1].parent = 0;
    specs[1].width = 80.0f;
    specs[1].height = 40.0f;
    specs[1].min_width = 80.0f;
    specs[2].parent = 0;
    specs[2].width = 80.0f;
    specs[2].height = 40.0f;
    specs[2].min_width = 80.0f;
    const std::vector<YogaFrame> frames = layoutYoga(specs);
    expect_true("yoga keeps both items at their minimum",
                frames.size() == 3 && frames[1].width >= 80.0f - 0.1f &&
                    frames[2].width >= 80.0f - 0.1f && frames[2].x >= 80.0f - 0.1f);
  }

  {
    const std::vector<YogaFrame> shell = layoutEditorShell(420.0f, 200.0f);
    expect_true("shell has every slot", shell.size() == static_cast<std::size_t>(EditorShellSlots::count));
    expect_true("a narrow editor keeps the save button",
                shell[EditorShellSlots::save].width >= 64.0f - 0.1f &&
                    shell[EditorShellSlots::undo].width >= 64.0f - 0.1f &&
                    shell[EditorShellSlots::play].width >= 22.0f - 0.1f);
    expect_true("the dock host is not crushed below its minimum",
                shell[EditorShellSlots::dock_host].height >= 80.0f - 0.1f &&
                    shell[EditorShellSlots::app_bar].height >= 48.0f - 0.1f);
  }

  {
    const std::vector<YogaFrame> panel = layoutPreviewPanel(280.0f, 160.0f, 4);
    expect_true("preview columns keep their minimums",
                panel[PreviewSlots::list_column].width >= 160.0f - 0.1f &&
                    panel[PreviewSlots::inspector].width >= 160.0f - 0.1f &&
                    panel[PreviewSlots::canvas].width >= 80.0f - 0.1f &&
                    panel[PreviewSlots::header_new].width >= 40.0f - 0.1f &&
                    panel[PreviewSlots::library].height >= 18.0f + 22.0f * 4.0f - 0.1f);
  }

  {
    const std::vector<YogaFrame> hud = layoutHudStart(200.0f, 200.0f);
    const std::vector<YogaFrame> pause = layoutHudPause(200.0f, 200.0f);
    const std::vector<YogaFrame> sounds = layoutHudSettingsTab(800.0f, 800.0f, 2);
    expect_true("hud buttons are not crushed in a small window",
                hud.size() == static_cast<std::size_t>(HudStartSlots::count) &&
                    HudStartSlots::count == 5 &&
                    hud[1].width >= 240.0f - 0.1f && hud[1].height >= 36.0f - 0.1f &&
                    hud[0].x < 200.0f * 0.1f && hud[1].y > hud[0].y &&
                    pause.size() == static_cast<std::size_t>(HudPauseSlots::count) &&
                    pause[HudPauseSlots::button0].width >= 240.0f - 0.1f &&
                    sounds.size() == static_cast<std::size_t>(HudSettingsSlots::count) &&
                    sounds[static_cast<std::size_t>(HudSettingsSlots::volume0 + 1)].width >= 36.0f - 0.1f &&
                    sounds[static_cast<std::size_t>(HudSettingsSlots::apply)].y >
                        sounds[static_cast<std::size_t>(HudSettingsSlots::volume0)].y);
    const std::vector<YogaFrame> rows = layoutStackedRows(3, 22.0f, 100.0f);
    expect_true("list rows keep their height",
                rows.size() == 3 && rows[0].height >= 22.0f - 0.1f &&
                    std::fabs(rows[2].y - 44.0f) < 0.1f);
  }

  {
    const YogaAxisFace narrow = layoutAxisFace(52.0f, 22.0f, true, true, false);
    const YogaAxisFace wide = layoutAxisFace(96.0f, 22.0f, true, true, false);
    expect_true("a narrow axis cell keeps the number",
                narrow.value.width >= 20.0f && narrow.value.x + narrow.value.width <= 52.0f + 0.1f);
    expect_true("a wide axis cell still has the unit",
                wide.unit.width >= 12.0f && wide.value.width >= 20.0f);
    const YogaButtonFace save = layoutButtonFace(64.0f, 22.0f, "Save", false, 10.0f);
    const YogaButtonFace hug = layoutButtonFace(0.0f, 22.0f, "Save", false, 10.0f);
    expect_true("a fixed button stays wide enough for its label",
                save.width >= 28.0f && save.label.width >= 8.0f &&
                    save.label.x >= 10.0f - 0.1f &&
                    save.label.x + save.label.width <= 64.0f + 0.1f);
    expect_true("a hugged button is centered on its own width",
                hug.width + 0.1f >= hug.label.x + hug.label.width && hug.label.x >= 10.0f - 0.1f);
    const YogaButtonFace icon = layoutButtonFace(28.0f, 24.0f, "", true, 10.0f);
    expect_true("an icon button centers the glyph",
                icon.icon.width >= 14.0f - 0.1f && icon.icon.x > 0.0f &&
                    icon.icon.x + icon.icon.width < 28.0f);
    const std::vector<YogaFrame> column = layoutPaddedColumn(200.0f, {22.0f, 0.0f, 22.0f}, 20.0f, 12.0f);
    expect_true("a modal column skips an empty row and keeps the padding",
                column.size() == 4 && column[0].height >= 20.0f + 22.0f + 12.0f + 22.0f + 20.0f - 0.1f &&
                    column[1].y >= 20.0f - 0.1f && column[2].height < 0.1f &&
                    column[3].y >= column[1].y + 22.0f + 12.0f - 0.1f);
    const std::vector<YogaFrame> buttons =
        layoutEndAlignedButtons(300.0f, 22.0f, {"Cancel", "Delete"}, true);
    expect_true("dialog buttons pack to the end of the row",
                buttons.size() == 2 && buttons[1].x > buttons[0].x &&
                    buttons[1].x + buttons[1].width <= 300.0f + 0.1f &&
                    buttons[1].x + buttons[1].width >= 300.0f - 0.1f);
    const std::vector<YogaFrame> picker = layoutColorPicker(228.0f, false);
    const std::vector<YogaFrame> picker_alpha = layoutColorPicker(228.0f, true);
    expect_true("the color picker drops the alpha row without a gap",
                picker.size() >= 21 && picker[17].height < 0.1f &&
                    picker_alpha[17].height >= 22.0f - 0.1f &&
                    picker[20].y + 0.1f < picker_alpha[20].y);
    const std::vector<YogaFrame> projects = layoutProjectManager(1100.0f, 700.0f, 3);
    expect_true("the project manager keeps the bar and the side actions",
                projects.size() == static_cast<std::size_t>(ProjectSlots::count) &&
                    projects[ProjectSlots::bar].height >= 48.0f - 0.1f &&
                    projects[ProjectSlots::right].width >= 140.0f - 0.1f &&
                    projects[ProjectSlots::open].y + 0.1f >= 34.0f &&
                    projects[ProjectSlots::row_stride].height >= 62.0f - 0.1f);
    const std::vector<YogaFrame> strip = layoutToolStrip();
    expect_true("the transform strip hugs five buttons and two gaps",
                strip.size() == static_cast<std::size_t>(ToolStripSlots::count) &&
                    std::fabs(strip[ToolStripSlots::root].width - 172.0f) < 0.5f &&
                    std::fabs(strip[ToolStripSlots::move].x - 4.0f) < 0.5f &&
                    strip[ToolStripSlots::space].x > strip[ToolStripSlots::scale].x + 28.0f);
    const std::vector<YogaFrame> menu = layoutMenuRows(200.0f, 3);
    expect_true("piercing rows stack under the menu padding",
                menu.size() == 4 && std::fabs(menu[0].height - 86.0f) < 0.5f &&
                    std::fabs(menu[1].y - 4.0f) < 0.5f && std::fabs(menu[3].y - 56.0f) < 0.5f);
    const std::vector<YogaFrame> canvas = layoutAnimationCanvas(360.0f, 320.0f, 2, 1, true);
    expect_true("the animation canvas keeps the header and the node stride",
                canvas.size() == static_cast<std::size_t>(CanvasSlots::count) &&
                    canvas[CanvasSlots::header].y >= 8.0f - 0.1f &&
                    canvas[CanvasSlots::save].x > canvas[CanvasSlots::title].x &&
                    canvas[CanvasSlots::close].x + canvas[CanvasSlots::close].width <= 352.0f + 0.5f &&
                    canvas[CanvasSlots::node_list].y > canvas[CanvasSlots::nodes_label].y &&
                    std::fabs(canvas[CanvasSlots::node_kind].width - 100.0f) < 0.5f &&
                    std::fabs(canvas[CanvasSlots::node_stride].height - 18.0f) < 0.5f);
    const std::vector<YogaFrame> card = layoutAttachmentCard(280.0f, 360.0f, 0, 0, 0, "");
    expect_true("a transform card places the header and three axis columns",
                card.size() == static_cast<std::size_t>(CardSlots::count) &&
                    card[CardSlots::header].height >= 26.0f - 0.1f &&
                    card[CardSlots::flick].y >= 27.0f - 0.1f &&
                    card[CardSlots::pos_label].y >= 8.0f - 0.1f &&
                    card[CardSlots::pos_row].y > card[CardSlots::pos_label].y &&
                    card[CardSlots::axis1].x > card[CardSlots::axis0].x &&
                    card[CardSlots::axis2].x > card[CardSlots::axis1].x);
    const std::vector<YogaFrame> sphere = layoutAttachmentCard(280.0f, 360.0f, 9, 1, 0, "");
    expect_true("a sphere collider drops the box halves",
                sphere[CardSlots::col_hx].height < 0.1f &&
                    sphere[CardSlots::col_radius].height >= 22.0f - 0.1f &&
                    sphere[CardSlots::col_radius].y > sphere[CardSlots::col_mask].y &&
                    sphere[CardSlots::col_remove].y > sphere[CardSlots::col_radius].y);
    const std::vector<YogaFrame> behaviour = layoutAttachmentCard(280.0f, 360.0f, 6, 0, 2, "");
    expect_true("behaviour props keep a stride before the remove button",
                behaviour[CardSlots::beh_prop].height >= 22.0f - 0.1f &&
                    behaviour[CardSlots::beh_stride].height >= 28.0f - 0.1f &&
                    behaviour[CardSlots::beh_remove].y + 0.1f >=
                        behaviour[CardSlots::beh_prop].y + 2.0f * behaviour[CardSlots::beh_stride].height);
    const std::vector<YogaFrame> lanes = layoutStackedRows(4, 18.0f, 200.0f);
    expect_true("profiler-style lanes keep a uniform stride",
                lanes.size() == 4 && std::fabs(lanes[3].y - 54.0f) < 0.1f &&
                    lanes[1].height >= 18.0f - 0.1f);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
