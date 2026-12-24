"""Generate production Power UI checks for host doubles or native LVGL surfaces."""
import argparse
import re
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--root', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--native-surface', action='store_true')
args = parser.parse_args()
headers = args.root / 'components/espcontrol'
layout_source = (headers / 'button_grid_layout.h').read_text(encoding='utf-8')
layout = layout_source[layout_source.index('inline void configure_button_label_wrap('):]
clock = (headers / 'clock_bar.h').read_text(encoding='utf-8')
formatter = clock[clock.index('inline void format_fixed_decimal('):clock.index('inline void format_fixed_decimal_unit(')]
navigation = (headers / 'button_grid_navigation_driver.h').read_text(encoding='utf-8')
def function(name, source=navigation):
    match = re.search(r'^inline [^\n]*\b' + re.escape(name) + r'\([^;{}]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('Missing production function: ' + name)
    start = match.start()
    brace = match.end() - 1
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]
contrast = '\n'.join(function(name, layout_source) for name in (
    'apply_button_colors', 'apply_card_descendant_text_color', 'sync_card_checked_text_color',
    'card_text_contrast_event_cb', 'bind_card_text_contrast_events'))
sensor = '\n'.join(function(name, (headers / 'button_grid_subpages.h').read_text(encoding='utf-8')) for name in ('create_grid_card_button', 'create_card_sensor_container', 'create_dynamic_card_slot', 'setup_subpage_back_card'))
theme_source = (headers / 'theme_runtime_ui.h').read_text(encoding='utf-8')
theme_helpers = '\n'.join(function(name, theme_source) for name in ('theme_grid_state_text_color', 'theme_apply_grid_button'))

display_source = (headers / 'button_grid_display.h').read_text(encoding='utf-8')
grid_source = (headers / 'button_grid_grid.h').read_text(encoding='utf-8')
font_roles = re.search(r'struct DisplayFontRoles \{[\s\S]*?^\};', display_source, re.M)[0]
small_font = function('display_small_text_font', display_source)
sensor += '\n' + function('apply_standard_sensor_number_style', grid_source)
sensor += '\nnamespace espcontrol::cards {\n' + function('sensor_driver_apply_background',
    (headers / 'button_grid_sensor_driver.h').read_text(encoding='utf-8')) + '\n}'
modal_source = (headers / 'button_grid_modal.h').read_text(encoding='utf-8')
modal_structs = modal_source[modal_source.index('struct ControlModalLayout {'):
    modal_source.index('\n};', modal_source.index('struct ControlModalShell {')) + 3]
if args.native_surface:
    power = (headers / 'button_grid_power.h').read_text(encoding='utf-8')
    helpers = '\n'.join((
        function('display_correct_color', display_source),
        function('create_grid_card_button', (headers / 'button_grid_subpages.h').read_text(encoding='utf-8')),
        'namespace espcontrol::cards {\n' + function('sensor_driver_apply_background',
            (headers / 'button_grid_sensor_driver.h').read_text(encoding='utf-8')) + '\n}',
        function('power_flow_style_status', power),
        function('power_flow_layout_status', power),
        function('power_flow_apply_surfaces', power),
    ))
    template = Path(__file__).parent.parent / 'native_power_surface/power_surface_render_test.cpp.in'
    args.output.write_text(template.read_text(encoding='utf-8').replace('// @surface_helpers', helpers), encoding='utf-8')
    raise SystemExit(0)

tabs = '\n'.join(function(name, modal_source) for name in (
    'control_modal_geometry_frame', 'control_modal_calc_tab_layout', 'control_modal_calc_content_layout',
    'control_modal_apply_tab_row', 'control_modal_create_tab_row', 'control_modal_center_tab_icon',
    'control_modal_tab_icon_zoom', 'control_modal_layout_tab_button', 'control_modal_icon_label',
    'control_modal_create_flat_icon_button'))
tabs += '\n' + function('theme_restyle_tab', (headers / 'theme_runtime_tree.h').read_text(encoding='utf-8'))
titles = clock[clock.index('inline std::vector<lv_obj_t *> &clock_bar_temperature_labels('):
               clock.index('inline void clock_bar_restore_subpage_label(')]
template = Path(__file__).with_name('power_ui_test.cpp.in').read_text(encoding='utf-8')
args.output.write_text(template.replace('// @control_modal_shell', modal_structs).replace('// @tabs', tabs).replace('// @titles', titles).replace('// @display_font_roles', font_roles).replace('// @small_text_helper', small_font).replace('// @production_helpers', 'inline void bind_card_text_contrast_events(lv_obj_t *);\n' + formatter + contrast + layout + sensor + theme_helpers), encoding='utf-8')
