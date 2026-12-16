# Ассеты для CYD-погоды: раскладка, палитра, промты

Экран **240×320**, 1:1, без ретина-масштаба. Всё, что ниже, — точные пиксели,
которые прошивка уже использует.

## Раскладка

| Блок | x, y | размер |
|---|---|---|
| Сцена неба (спрайт) | `0, 0` | **240×116** |
| Карточка «День» | `6, 118` | **110×104** |
| Карточка «Ночь» | `124, 118` | **110×104** |
| Плитка 1 (влажность) | `6, 226` | **110×28** |
| Плитка 2 (CO₂) | `124, 226` | **110×28** |
| Плитка 3 (воздух) | `6, 256` | **110×28** |
| Плитка 4 (давление) | `124, 256` | **110×28** |
| Навигация | `0, 288` | **240×32** |

Внутри карточки: заголовок по центру `y+7` (шрифт 12 px), иконка пламени
`(x+96, y+14)` — 12 px, кольцо-гейдж центр `(x+55, y+50)` R=28/21, значение
шрифтом 22 px по центру кольца, кнопки-пилюли `(x+8, y+76, 44×22)` и
`(x+58, y+76, 44×22)`.

В плитке: иконка 13 px в `(x+15, y+14)`, подпись 10 px в `(x+28, y+3)`,
значение 16 px в `(x+28, y+12)`.

В навбаре: иконка 16 px в `(cx, 300)`, подпись 10 px под ней; `cx` = 44 / 120 / 196.

## Палитра (используй эти же hex во всех ассетах)

```
панель          #0B1220
карточка        #141C2E
карточка active #1E2A42
акцент (тепло)  #FFBA4A
огонь / тревога #FF6B5A
холод           #7FB4FF
норма / eco     #6FE3A2
внимание        #FFCC55
текст           #E9F1FF
второстепенный  #8FA2BF
```

## Общий стиль — дописывай к каждому промту

> flat vector illustration, iOS Weather / Apple Home aesthetic, smooth gradients,
> soft ambient light, no outlines, no texture, no text, no watermark, no logo,
> clean geometric shapes, transparent background, crisp edges, 1x resolution,
> PNG-32 with alpha

---

## 1. Фоны неба — 240×116, четыре времени суток

Код рисует поверх солнце/луну, облака и осадки, поэтому фон — только небо и
горизонт. Силуэты прижимай к нижним 24–34 px, чтобы анимация их не задевала.

**bg_morning.png**
> vertical gradient sky from deep indigo #2A2350 at the top through dusty rose
> #C97C7A to warm amber #F2A46A at the horizon, low sun glow on the left,
> distant pine treeline silhouette in dark teal #16202F hugging the bottom edge,
> one small house silhouette with a lit amber window on the right

**bg_day.png**
> vertical gradient sky from #1E6EC2 at the top to #8FD0F2 at the horizon,
> bright soft halo where a high sun will sit on the upper left, a few thin distant
> cumulus strips, muted green-blue treeline silhouette #1B3A34 along the bottom,
> tiny house silhouette with a chimney on the right

**bg_sunset.png**
> vertical gradient sky from deep violet #3A2A5C through magenta #B4566E to
> burning orange #F2834E at the horizon, large soft sun glow low on the right,
> layered near-black tree silhouettes #14121F at the bottom, small house
> silhouette with warm glowing windows

**bg_night.png**
> vertical gradient night sky from #060A1E to #141E3C, faint milky-way haze band
> across the top, very few tiny stars, dark navy treeline silhouette #0A1122 at
> the bottom, house silhouette with two warm amber windows

## 2. Светила

**sun.png — 64×64**
> round sun disc with soft radial corona, bright #FFF6C8 core fading through
> #FFD25E into fully transparent edges, eight short thin rays, no hard outline

**moon.png — 40×40**
> waxing crescent moon, pale cream #F0F3D6, soft crater speckles, faint cool
> glow around the edge, transparent background

## 3. Облака (для дрейфа по небу)

**cloud_small.png — 96×40**
> one soft cumulus cloud, top #E6EDF7 fading to #B8C8DC at the bottom,
> rounded fluffy silhouette, semi-transparent, no outline

**cloud_medium.png — 120×48**
> one bigger cumulus cloud with three lobes, same palette, slightly translucent,
> soft shadow under the belly

**cloud_dark.png — 140×56**
> heavy storm cloud, charcoal #4A5468 fading to #2C3244, dense rounded mass,
> subtle darker underbelly, no rain yet

## 4. Осадки и атмосфера

**fx_rain.png — 64×64 (tile)**
> sparse thin rain streaks, 2 px wide and 12–18 px long, 8° tilt, light blue
> #9ECDF6 at 60% opacity, evenly scattered, tileable, transparent background

**fx_snow.png — 24×24 (particle)**
> single soft snowflake particle, pure white, round blurred dot 3–6 px,
> transparent background

**fx_fog.png — 240×48 (tile)**
> horizontal fog band, smooth white-to-transparent gradient, soft wavy upper edge,
> about 40% opacity, no hard borders, tileable horizontally

**fx_lightning.png — 48×96**
> stylized lightning bolt, sharp zig-zag, pale yellow #FFF6A8 core with
> #FFFDF0 hot center and subtle glow, transparent background

**fx_stars.png — 240×116**
> sparse star field overlay, about 40 dots of 1–3 px, white with soft bloom,
> two or three brighter four-point sparkles, transparent background

## 5. Иконки состояния погоды — 40×40 (бейдж)

Общий промт для каждой: *single glyph, 2.5 px rounded strokes, flat, white
#E9F1FF, transparent background, centered, no shadow*

**wx_clear.png** — sun disc with eight short rays
**wx_partly.png** — sun half hidden behind one cloud
**wx_cloudy.png** — two overlapping soft clouds
**wx_rain.png** — cloud with three falling drops
**wx_storm.png** — cloud with a lightning bolt
**wx_snow.png** — cloud with three snowflakes
**wx_fog.png** — three horizontal wavy lines

## 6. UI-иконки — 16×16 и 24×24, монохром

**icon_flame.png** — *solid flame glyph, rounded tip, two-tone #FFBA4A core into
#FF8A3D base, transparent background*
**icon_flame_off.png** — *same flame silhouette as outline only, #4A5570*
**icon_drop.png** — *water droplet, #7FB4FF, glossy highlight upper-left*
**icon_co2.png** — *three-circle molecule cluster, #6FE3A2*
**icon_shield.png** — *shield with a check mark, #6FE3A2*
**icon_gauge.png** — *pressure dial, thin ring plus needle, #7FB4FF*
**nav_home.png** — *house outline*
**nav_settings.png** — *gear outline*
**nav_weather.png** — *cloud with a sun peeking from behind*

## 7. (Опционально) кольцо гейджа — 64×64

Код уже строит кольцо сам (`drawSmoothArc`) с градиентом зелёный → жёлтый →
красный. Отдельная картинка нужна только если хочешь свой рисунок кольца:

> circular gauge arc, 270° sweep starting at the bottom-left, 7 px thick with
> rounded caps, gradient along the arc from #6FE3A2 through #FFE066 to #FF6B5A,
> transparent background, no ticks, no numbers

---

## Экспорт

1. **PNG-32 с альфой**, ровно указанного размера.
2. Фоны — непрозрачные, иконки — прозрачные.
3. Текст внутри картинок не рисуем: надписи рисует прошивка.
4. Единый стиль: скругления 8 px в UI, толщина линий 2.5 px, только цвета из
   палитры.
5. Клади файлы в `esp32-weather-ha/assets/` с именами из этого документа.

## Что дальше

1. Ты кидаешь PNG в `assets/`.
2. Я прогоняю их через `tools/png2c.py` → RGB565 в `src/assets.h`
   (без PSRAM, картинки во flash) и заменяю процедурную графику на спрайты.
3. Пересобираю и прошиваю в COM10.

## Шрифт и кириллица

Встроенные шрифты TFT_eSPI без кириллицы. Здесь шрифты **уже сгенерированы** из
Segoe UI Semibold (`C:\Windows\Fonts\seguisb.ttf`) скриптом
`tools/genfont.py` в `src/fonts.h`: 5 размеров (10/12/16/22/34 px), 165 глифов,
4bpp anti-aliasing, ~79 КБ flash. Хочешь другой шрифт — положи TTF и запусти:

```bash
python tools/genfont.py -o src/fonts.h --face path/to/font.ttf
```
