// ---------------------------------------------------------------------------
// Корпус для ESP32-2432S024R (Cheap Yellow Display 2.4", 240x320, XPT2046)
//
// Две детали: лицевая рамка (bezel) и задняя крышка (tray), стягиваются
// четырьмя саморезами M2.5 по углам. Плата ложится на стойки рамки и
// поджимается рёбрами крышки, экран смотрит в окно.
//
// Печать: PETG/PLA, 0.2 мм, 3 периметра, без поддержек.
//
// ИЗМЕРИТЬ на своей плате и поправить (мм):
//   pcb_w, pcb_h      — габарит платы
//   glass_w, glass_h  — видимая область экрана по чёрной рамке
//   usb_w, usb_off    — ширина USB и смещение центра от левого края
//   screw_len         — длина самореза (нужна ~ (tray_in + 4))
// ---------------------------------------------------------------------------

show = "all";       // "bezel" | "tray" | "stand" | "both" | "all"

// ---- плата ---------------------------------------------------------------
pcb_w     = 50.0;
pcb_h     = 70.0;
pcb_t     = 1.6;

// ---- экран ---------------------------------------------------------------
glass_w   = 38.4;
glass_h   = 50.8;
glass_t   = 1.5;    // стекло + клей над платой

// ---- разъёмы -------------------------------------------------------------
usb_w     = 9.6;
usb_off   = 25.0;   // центр разъёма от левого края платы
usb_h     = 3.8;

// ---- корпус --------------------------------------------------------------
wall      = 2.4;
front_t   = 3.6;
gap       = 0.5;    // зазор плата/стенка
module_h  = 4.2;    // ESP32-модуль над платой
air       = 1.4;    // воздух над модулем
r_out     = 5.0;
post_d    = 5.0;
pilot_d   = 1.9;
screw_d   = 2.9;
lip       = 1.6;

// ---- производные ---------------------------------------------------------
outer_w  = pcb_w + 2 * (wall + gap) + 2 * lip;
outer_h  = pcb_h + 2 * (wall + gap) + 2 * lip;
inner_w  = pcb_w + 2 * gap;
inner_h  = pcb_h + 2 * gap;
pcb_z    = front_t + glass_t + 0.3 - lip;      // передняя плоскость платы
pcb_back = pcb_z + pcb_t;
tray_in  = pcb_back + module_h + air;           // внутренняя плоскость крышки
tray_out = tray_in + wall;
case_t   = tray_out;                            // толщина собранного корпуса
corner   = 3.6;

// ---- подставка -----------------------------------------------------------
st_w     = outer_w + 6;    // ширина основания
st_d     = 54;             // глубина основания
st_t     = 4.0;            // толщина основания
st_lip   = 3.0;            // толщина передней губы
st_liph  = 4.2;            // высота губы (не перекрывает экран)
st_tilt  = 14;             // наклон назад, градусы
st_backh = 32;             // высота задней опоры
st_backt = 5.0;            // толщина задней опоры
st_clr   = 0.6;            // зазор под корпус
posts    = [[-(outer_w / 2 - corner), -(outer_h / 2 - corner)],
           [ (outer_w / 2 - corner), -(outer_h / 2 - corner)],
           [-(outer_w / 2 - corner),  (outer_h / 2 - corner)],
           [ (outer_w / 2 - corner),  (outer_h / 2 - corner)]];

// --------------------------------------------------------------------------
module plate(w, h, t, r) {
  hull()
    for (sx = [-1, 1], sy = [-1, 1])
      translate([sx * (w / 2 - r), sy * (h / 2 - r), 0]) cylinder(r = r, h = t);
}

// ---- лицевая рамка -------------------------------------------------------
module bezel() {
  difference() {
    union() {
      plate(outer_w, outer_h, front_t, r_out);
      for (p = posts) translate([p[0], p[1], 0]) cylinder(d = post_d, h = tray_in);
    }
    // окно под активную область
    translate([0, 0, -1]) plate(glass_w, glass_h, front_t + 2, 2.5);
    // потай под чёрную окантовку стекла
    translate([0, 0, front_t - lip])
      plate(glass_w + 2 * lip, glass_h + 2 * lip, lip + 1.2, 4);
    // пилоты под саморезы
    for (p = posts)
      translate([p[0], p[1], tray_in - 7]) cylinder(d = pilot_d, h = 9);
  }
}

// ---- задняя крышка -------------------------------------------------------
module tray() {
  difference() {
    union() {
      // задняя плоскость
      translate([0, 0, tray_in]) plate(outer_w, outer_h, wall, r_out);
      // стенки от рамки до задней плоскости
      translate([0, 0, front_t])
        difference() {
          plate(outer_w, outer_h, tray_in - front_t, r_out);
          translate([0, 0, -1])
            plate(inner_w, inner_h, tray_in - front_t + 3, r_out - wall);
        }
      // рёбра, поджимающие плату к рамке
      for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * (pcb_w / 2 + gap - 0.7), sy * pcb_h * 0.28,
                   pcb_back - 0.8])
          cube([1.4, 8, 0.9], center = true);
    }
    // винты
    for (p = posts) translate([p[0], p[1], -1]) cylinder(d = screw_d, h = tray_out + 2);
    // окно USB в нижней стенке
    translate([-outer_w / 2 + wall + gap + lip + usb_off - usb_w / 2,
               -outer_h / 2 - 1, pcb_back - 0.4])
      cube([usb_w, wall + 3, usb_h]);
    // вентиляция в задней плоскости
    for (i = [-2:2])
      translate([i * 9 - 1.5, 6, tray_in - 1]) cube([3, 26, wall + 4]);
  }
}

// ---- подставка: корпус стоит на нижнем ребре с наклоном назад ------------
module stand() {
  front_y = -st_d / 2 + st_lip + st_clr;      // передняя плоскость корпуса
  back_y  = front_y + case_t;                 // задняя плоскость внизу
  shear   = st_backh * tan(st_tilt);          // уход назад кверху
  usb_x   = -outer_w / 2 + usb_off;           // центр USB по ширине

  difference() {
    union() {
      plate(st_w, st_d, st_t, 5);             // основание
      translate([0, -st_d / 2 + st_lip / 2, st_t])
        plate(st_w - 2, st_lip, st_liph, 2);  // передняя губа
      // наклонная задняя опора
      hull() {
        translate([0, back_y + st_clr + st_backt / 2, st_t])
          cube([st_w - 6, st_backt, 0.2], center = true);
        translate([0, back_y + st_clr + st_backt / 2 + shear, st_t + st_backh])
          cube([st_w - 6, st_backt, 0.2], center = true);
      }
    }
    // канал под USB-кабель: вниз через основание
    translate([usb_x, -st_d / 2 + st_lip - 0.5, -1])
      cube([15, case_t + 3, st_t + 2]);
    // окно в задней опоре, чтобы разъём не упирался
    translate([usb_x, back_y - 1, st_t])
      cube([15, st_backt + 8, 9]);
  }
}

// --------------------------------------------------------------------------
if (show == "bezel") bezel();
if (show == "tray")  tray();
if (show == "stand") stand();
if (show == "both") {
  bezel();
  translate([0, outer_h + 14, 0]) tray();
}
if (show == "all") {
  bezel();
  translate([outer_w + 14, 0, 0]) tray();
  translate([0, outer_h + 16, 0]) stand();
}
