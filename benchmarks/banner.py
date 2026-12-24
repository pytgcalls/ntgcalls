import argparse
import json
import math
from pathlib import Path
from xml.sax.saxutils import escape

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parent / '.github' / 'images' / 'benchmark.svg'
PRESETS = {
    'blue': ('#257de0', '#ffffff'),
    'orange': ('#f47230', '#ffffff'),
    'aqua': ('#00b894', '#ffffff'),
    'yellow': ('#f2a600', '#0b0b0b'),
    'magenta': ('#ee7fac', '#ffffff'),
    'green': ('#008a17', '#ffffff'),
    'violet': ('#6a4ce2', '#ffffff'),
    'red': ('#ec4647', '#ffffff'),
}
INK = '#191919'
MUTED = '#666666'
GRID = '#c2c2c2'
BORDER = '#e0e0e0'
SANS = (
    "Inter, 'Adwaita Sans', 'Segoe UI', system-ui, -apple-system, "
    'Helvetica, Arial, sans-serif'
)
SERIF = "'Source Serif 4', 'Noto Serif', Georgia, 'Times New Roman', serif"
TITLE_SIZE = 52
SUBTITLE_SIZE = 25
PANEL_SIZE = 27
NAME_SIZE = 22
VALUE_SIZE = 20.5
AXIS_SIZE = 20
BADGE_SIZE = 17
NOTE_SIZE = 21
MARGIN = 44
AXIS_WIDTH = 60
PLOT_TOP = 240
PLOT_HEIGHT = 380
BAR_WIDTH = 62
BAR_PITCH = 72
PANEL_GAP = 44
BADGE = 42
LABEL_HEIGHT = 250
NOTE_HEIGHT = 60
MAX_GRID_STEPS = 5


def tag(name, content='', **attributes):
    fields = ''.join(
        f' {key.replace("_", "-")}="{value}"'
        for key, value in attributes.items()
    )
    return f'<{name}{fields}>{content}</{name}>'


def box(x, y, width, height, fill, **attributes):
    return tag(
        'rect',
        x=f'{x:g}',
        y=f'{y:g}',
        width=width,
        height=height,
        fill=fill,
        **attributes,
    )


def text(
    x,
    y,
    content,
    size,
    color=INK,
    anchor='start',
    weight=400,
    family=SANS,
    **attributes,
):
    return tag(
        'text',
        escape(content),
        x=f'{x:g}',
        y=f'{y:g}',
        font_family=family,
        font_size=size,
        font_weight=weight,
        fill=color,
        text_anchor=anchor,
        **attributes,
    )


def assign_colors(engines):
    used = {engine['color'] for engine in engines if 'color' in engine}
    free = [name for name in PRESETS if name not in used]
    if len(engines) > len(PRESETS):
        raise SystemExit(f'At most {len(PRESETS)} engines can be drawn')
    return [
        PRESETS[engine['color'] if 'color' in engine else free.pop(0)]
        for engine in engines
    ]


def axis_step(highest):
    raw = highest / MAX_GRID_STEPS
    magnitude = 10 ** math.floor(math.log10(raw))
    return next(
        factor * magnitude
        for factor in (1, 2, 2.5, 5, 10)
        if factor * magnitude >= raw
    )


def rank(values):
    return sorted(
        range(len(values)),
        key=lambda index: (values[index] is None, values[index] or 0),
    )


def format_share(value):
    return f'{value:.{1 if value >= 10 else 2}f}%'


def draw_bar(x, value, limit, color):
    bottom = PLOT_TOP + PLOT_HEIGHT
    center = x + BAR_WIDTH / 2
    track = (x, PLOT_TOP, BAR_WIDTH, PLOT_HEIGHT)
    if value is None:
        return [
            box(*track, 'url(#missing)'),
            text(center, bottom - 12, 'n/a', VALUE_SIZE, MUTED, 'middle'),
        ]
    height = value / limit * PLOT_HEIGHT
    top = bottom - height
    radius = min(4, height)
    outline = (
        f'M{x:g} {bottom} V{top + radius:g} '
        f'q0 {-radius:g} {radius:g} {-radius:g} '
        f'H{x + BAR_WIDTH - radius:g} '
        f'q{radius:g} 0 {radius:g} {radius:g} V{bottom} Z'
    )
    return [
        box(*track, color, fill_opacity=0.08),
        tag('path', d=outline, fill=color),
        text(
            center,
            top - 10,
            format_share(value),
            VALUE_SIZE,
            INK,
            'middle',
            600,
        ),
    ]


def draw_name(x, engine, fill, ink, weight):
    top = PLOT_TOP + PLOT_HEIGHT + 14
    center = x + BAR_WIDTH / 2
    name_x = center + 6
    name_y = top + BADGE + 20
    return [
        box(center - BADGE / 2, top, BADGE, BADGE, fill, rx=9),
        text(
            center,
            top + BADGE / 2 + 6,
            engine['badge'],
            BADGE_SIZE,
            ink,
            'middle',
            700,
        ),
        text(
            name_x,
            name_y,
            engine['name'],
            NAME_SIZE,
            anchor='end',
            weight=weight,
            transform=f'rotate(-55 {name_x:g} {name_y})',
        ),
    ]


def draw_note(note, top, left, right):
    return [
        tag('line', x1=left, x2=right, y1=top, y2=top, stroke=BORDER),
        text(left, top + 37, note, NOTE_SIZE, MUTED),
    ]


def render(data):
    engines = data['engines']
    scenarios = data['scenarios']
    for scenario in scenarios:
        if len(scenario['values']) != len(engines):
            raise SystemExit(
                f'"{scenario["name"]}" needs {len(engines)} values'
            )
    colors = assign_colors(engines)
    values = [
        value
        for scenario in scenarios
        for value in scenario['values']
        if value is not None
    ]
    highest = max(values)
    step = axis_step(highest)
    steps = math.ceil(highest / step)
    limit = step * steps
    panel_width = BAR_PITCH * (len(engines) - 1) + BAR_WIDTH
    plot_left = MARGIN + AXIS_WIDTH
    plot_right = (
        plot_left
        + len(scenarios) * panel_width
        + (len(scenarios) - 1) * PANEL_GAP
    )
    width = plot_right + MARGIN
    note_top = PLOT_TOP + PLOT_HEIGHT + LABEL_HEIGHT
    height = note_top + NOTE_HEIGHT
    shapes = []
    for panel, scenario in enumerate(scenarios):
        left = plot_left + panel * (panel_width + PANEL_GAP)
        shapes.append(
            text(
                left,
                PLOT_TOP - 26,
                scenario['name'],
                PANEL_SIZE,
                INK,
                weight=600,
            )
        )
        for slot, index in enumerate(rank(scenario['values'])):
            x = left + slot * BAR_PITCH
            value = scenario['values'][index]
            shapes += draw_bar(x, value, limit, colors[index][0])
            weight = 400 if index else 700
            shapes += draw_name(x, engines[index], *colors[index], weight)
    grid = []
    for line in range(steps + 1):
        y = PLOT_TOP + PLOT_HEIGHT * (1 - line / steps)
        grid += [
            tag(
                'line',
                x1=plot_left - 8,
                x2=plot_right + 8,
                y1=f'{y:g}',
                y2=f'{y:g}',
                stroke=GRID,
                stroke_dasharray='3 5',
            ),
            text(
                plot_left - 18,
                y + 6,
                f'{line * step:g}%',
                AXIS_SIZE,
                MUTED,
                'end',
            ),
        ]
    legend = []
    if any(None in scenario['values'] for scenario in scenarios):
        legend = [
            box(plot_right - 186, 66, 26, 20, 'url(#missing)', rx=3),
            text(plot_right, 82, 'Not measured', NAME_SIZE, anchor='end'),
        ]
    hatch = tag(
        'pattern',
        box(0, 0, 12, 12, '#f4f4f4') + box(0, 0, 5, 12, '#dcdcdc'),
        id='missing',
        width=12,
        height=12,
        patternUnits='userSpaceOnUse',
        patternTransform='rotate(45)',
    )
    shapes = [
        tag('title', escape(data['title'])),
        tag('defs', hatch),
        box(
            1,
            1,
            width - 2,
            height - 2,
            '#ffffff',
            stroke=BORDER,
            stroke_width=2,
        ),
        text(MARGIN, 88, data['title'], TITLE_SIZE, family=SERIF),
        text(MARGIN, 130, data['subtitle'], SUBTITLE_SIZE, MUTED),
        *legend,
        *grid,
        *shapes,
        *draw_note(data['note'], note_top, MARGIN, plot_right),
    ]
    return (
        tag(
            'svg',
            '\n' + '\n'.join(shapes) + '\n',
            xmlns='http://www.w3.org/2000/svg',
            viewBox=f'0 0 {width} {height}',
            width=width,
            height=height,
            role='img',
        )
        + '\n'
    )


def save(data, output=OUTPUT):
    output.write_text(render(data), encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(
        description='Draw the benchmark banner from results.json'
    )
    parser.add_argument('--results', type=Path, default=HERE / 'results.json')
    parser.add_argument('--output', type=Path, default=OUTPUT)
    args = parser.parse_args()
    save(json.loads(args.results.read_text(encoding='utf-8')), args.output)
    print(args.output)


if __name__ == '__main__':
    main()
