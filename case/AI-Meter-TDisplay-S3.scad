// ============================================================
// AI-Meter 外壳 —— ESP32-S3 小板（62×32×11mm，屏幕近满正面）
// OpenSCAD 参数化模型（两件式：下壳 + 上盖，卡扣装配）
//
// 外形：五边形 —— 右上角为带完整壁厚的 45° 斜边（基础造型，
//       与赛博朋克装饰无关，cyber=false 也保留）。
//
// 使用方法：
//   1. 用 OpenSCAD 打开，F5 预览，F6 渲染
//   2. 修改下方 part = "bottom" / "top" / "all"
//   3. F6 渲染后 File → Export → Export as STL
//   4. 打印方向：下壳直接平放；上盖翻转 180°（装饰面朝下贴热床）
//
// ★★★ 必测清单（本板屏幕/按键/触摸圆点位置为照片估计值）★★★
//   - scr_*  屏幕开窗：需露出整个液晶屏 + 金色触摸圆点
//   - btn_*  USB 口两侧两颗白色按键的孔位与孔径
//   - above  屏幕组件超出 PCB 的高度（H=11 扣掉板厚和背面器件）
//   - under  背面器件（JST 座等）高度 + 是否塞电池
// ============================================================

// ---------- 总开关 ----------
part = "all";            // "bottom" | "top" | "all"（all 为装配预览，打印请分开导出）

// ---------- PCB 尺寸（实测标注：62×32×11） ----------
pcb_l   = 62.0;          // 板长（USB-C 在 x=0 端）
pcb_w   = 32.0;          // 板宽
pcb_t   = 1.6;           // 板厚
fit_gap = 0.4;           // PCB 与内腔左/下/上边的单边间隙
pcb_dx  = 2.0;           // PCB 右端额外让位（给斜切角腾空间）

// ---------- 斜切角（基础造型：右上角 45° 斜边，五边形轮廓） ----------
chamfer = 6.0;           // 切角量（mm），上限 ≈ 4.4 + pcb_dx

// ---------- 结构参数 ----------
wall    = 1.8;           // 侧壁厚（斜边处壁厚同样由此保证）
floor_t = 1.6;           // 下壳底厚
lid_t   = 1.8;           // 上盖顶板厚
under   = 8.0;           // PCB 下方空间（背面 JST 座约5mm + 余量；
                         //   若板载充电，可直接塞 603048 电池，无需充放电模块）
above   = 4.0;           // PCB 上方空间（屏幕组件高度，★实测核对）
corner_r = 3.0;          // 外壳主圆角
chamfer_r = 1.0;         // 斜边两端的过渡圆角

// ---------- 卡扣装配（无螺钉） ----------
snap_clear = 0.15;       // 卡扣裙边与下壳内壁单边间隙
skirt_t = 0.9;           // 上盖裙边厚度
skirt_h = 3.0;           // 裙边高度
bead    = 0.35;          // 卡扣凸点外凸量
groove_d = 0.5;          // 下壳凹槽深度（≥ bead + snap_clear）

// ---------- 屏幕开窗（★必测：需露出液晶屏 + 金色触摸圆点） ----------
scr_x0  = 5.5;           // 开窗左缘距 PCB 左端（触摸圆点在左端附近，别挡住）
scr_y0  = 2.5;           // 开窗下缘距 PCB 下边
scr_w   = 52.5;          // 开窗宽
scr_h   = 27.0;          // 开窗高
scr_rim = 1.5;           // 开窗周边压屏唇边宽度
scr_groove_gap = 1.8;    // 屏幕装饰凹线与开窗边缘的距离
scr_groove_w   = 0.8;    // 凹线宽度（直角）
scr_groove_d   = 0.8;    // 凹线深度（不切穿顶板）
scr_line_ch    = 2.5;    // 凹线框右上/左下 45° 斜角量（mm）

// ---------- 开口 ----------
usb_w   = 10.0;          // USB-C 开口宽（x=0 短边，居中）
usb_h   = 4.5;           // USB-C 开口高
// USB 口两侧白色按键（★必测孔位；朝上面，从上盖顶板开孔）
btn_x   = 2.5;           // 按键中心距 PCB 左端
btn1_y  = 5.5;           // 按键1中心距 PCB 下边
btn2_y  = 26.5;          // 按键2中心距 PCB 下边
btn_dia = 3.2;           // 按键孔直径
header_cutouts = false;  // 两长边是否开排针出线槽

// ---------- 赛博朋克风格装饰 ----------
cyber   = true;          // 装饰总开关（false = 纯净五边形版）
cp_text = "Arasaka";        // 上盖凹字内容（竖排，屏幕右侧窄条）
cp_text_size = 4.0;      // 凹字字高（mm，右侧条宽约 6mm，不宜超 5.5）
cp_text_h    = 0.8;      // 凹字深度（mm）

// ---------- 底部散热缝 ----------
vent_x0 = 40.0;          // 散热区起点（距外壳左端，对准 ESP32 模组所在端）
vent_y0 = 6.0;           // 散热区起点（距外壳前边）
vent_w  = 20.0;          // 散热区宽
vent_h  = 20.0;          // 散热区深
vent_slit  = 1.4;        // 单条缝宽
vent_pitch = 3.4;        // 缝中心距

// ---------- 派生尺寸（勿改） ----------
inner_l = pcb_l + 2*fit_gap + pcb_dx;
inner_w = pcb_w + 2*fit_gap;
outer_l = inner_l + 2*wall;
outer_w = inner_w + 2*wall;
pcb_x0  = wall + fit_gap;
pcb_y0  = wall + fit_gap;
bottom_h = floor_t + under + pcb_t;    // 下壳总高
cover_h  = above + lid_t;              // 上盖总高

// ============================================================
// 2D 轮廓：五边形（右上角斜边 + 圆角），壁厚由 offset 内缩保证
// ============================================================
module outline_outer() {
    hull() {
        translate([corner_r, corner_r]) circle(corner_r, $fn=40);
        translate([outer_l-corner_r, corner_r]) circle(corner_r, $fn=40);
        // 右上斜边两端用小圆角过渡
        translate([outer_l-chamfer_r, outer_w-chamfer-chamfer_r]) circle(chamfer_r, $fn=24);
        translate([outer_l-chamfer-chamfer_r, outer_w-chamfer_r]) circle(chamfer_r, $fn=24);
        translate([corner_r, outer_w-corner_r]) circle(corner_r, $fn=40);
    }
}

// 内腔轮廓：均匀内缩，斜边处同样保持 wall 壁厚
module outline_inner() {
    offset(delta = -wall) outline_outer();
}

// 环形截面（卡扣裙边/凸点/凹槽用）
module ring(d_outer, d_inner) {
    difference() {
        offset(delta = d_outer) outline_outer();
        offset(delta = d_inner) outline_outer();
    }
}

module pcb_ghost() {                     // 半透明 PCB 预览
    %translate([pcb_x0, pcb_y0, floor_t+under])
        cube([pcb_l, pcb_w, pcb_t]);
}

// 屏幕凹线框截面：以开窗为基准外扩 inset，
// 直角矩形但右上 / 左下两个角做 45° 斜切（与外壳斜边呼应）
module scr_frame(inset) {
    gx0 = pcb_x0 + scr_x0 - inset;
    gy0 = pcb_y0 + scr_y0 - inset;
    gx1 = pcb_x0 + scr_x0 + scr_w + inset;
    gy1 = pcb_y0 + scr_y0 + scr_h + inset;
    c = scr_line_ch;
    polygon([[gx0 + c, gy0],   // 左下斜切
             [gx1,     gy0],
             [gx1,     gy1 - c], // 右上斜切
             [gx1 - c, gy1],
             [gx0,     gy1],
             [gx0,     gy0 + c]]);
}

// ============================================================
// 下壳：器件/电池仓 + PCB 承台 + 卡扣凹槽 + USB 口 + 底部散热缝
// ============================================================
module case_bottom() {
    difference() {
        linear_extrude(bottom_h) outline_outer();

        // 内腔（从底面 floor_t 开始挖到顶）
        translate([0, 0, floor_t])
            linear_extrude(bottom_h) outline_inner();

        // 卡扣凹槽：内壁顶部一圈浅槽（与上盖裙边凸点咬合）
        translate([0, 0, bottom_h - 2.2])
            linear_extrude(0.9) ring(-wall + groove_d, -wall);

        // USB-C 开口（x=0 短边，垂直居中于 PCB 高度）
        translate([-1, (outer_w-usb_w)/2, floor_t+under-1.2])
            cube([wall+2, usb_w, usb_h+2.4]);

        // 底面散热细缝
        for (x = [vent_x0 : vent_pitch : vent_x0 + vent_w - vent_slit])
            translate([x, vent_y0, -0.1])
                cube([vent_slit, vent_h, floor_t + 0.2]);

        // 排针出线槽（默认关闭，用到 GPIO 排针才开）
        if (header_cutouts) {
            translate([wall+8, -1, bottom_h-2.5])
                cube([inner_l-16, wall+2, 3]);
            translate([wall+8, outer_w-wall-1, bottom_h-2.5])
                cube([inner_l-16, wall+2, 3]);
        }

        // ===== 赛博朋克装饰：侧壁斜向刻线（切入表层 0.9mm，不穿壁） =====
        if (cyber) {
            for (i = [0:6]) {
                translate([6 + i*9, -0.1, -8])                 // 前侧壁
                    rotate([0, -25, 0])
                        cube([1.6, 1.0, bottom_h + 16]);
                translate([6 + i*9, outer_w - 0.9, -8])        // 后侧壁
                    rotate([0, -25, 0])
                        cube([1.6, 1.0, bottom_h + 16]);
            }
        }
    }

    // PCB 长边支撑条（承起 PCB，下方为器件/电池仓）
    translate([pcb_x0, wall, floor_t+under-1.2])
        cube([pcb_l, 1.2, 1.2]);
    translate([pcb_x0, wall+inner_w-1.2, floor_t+under-1.2])
        cube([pcb_l, 1.2, 1.2]);
}

// ============================================================
// 上盖：大屏开窗 + 按键孔 + 卡扣裙边 + 压屏唇边
// 方向约定：z=0 一侧为内腔开口（朝向 PCB），z=cover_h 为装饰顶板
// ============================================================
module case_top() {
    difference() {
        union() {
            // 盖体
            linear_extrude(cover_h) outline_outer();

            // 卡扣裙边（向下伸入下壳，z<0）
            translate([0, 0, -skirt_h])
                linear_extrude(skirt_h)
                    ring(-wall - snap_clear, -wall - snap_clear - skirt_t);

            // 裙边凸点（与下壳凹槽咬合）
            translate([0, 0, -2.25])
                linear_extrude(0.7)
                    ring(-wall - snap_clear + bead, -wall - snap_clear);
        }

        // 内腔（开口朝下，深度 above，顶板 lid_t 在上方）
        translate([0, 0, -0.1])
            linear_extrude(above + 0.1) outline_inner();

        // 屏幕开窗（顶板穿透；需露出触摸圆点）
        translate([pcb_x0+scr_x0, pcb_y0+scr_y0, above - 0.1])
            cube([scr_w, scr_h, lid_t + 0.2]);

        // USB 口两侧按键孔 ×2（顶板穿透，★必测孔位）
        for (by = [btn1_y, btn2_y])
            translate([pcb_x0+btn_x, pcb_y0+by, above - 0.1])
                cylinder(d=btn_dia, h=lid_t + 0.2, $fn=24);

        // ===== 赛博朋克装饰（减法部分） =====
        if (cyber) {
            // 屏幕开窗周围的装饰凹线（直角凹槽环，右上/左下 45° 斜角）
            translate([0, 0, cover_h - scr_groove_d])
                linear_extrude(scr_groove_d + 0.1)
                    difference() {
                        scr_frame(scr_groove_gap + scr_groove_w);
                        scr_frame(scr_groove_gap);
                    }

            // 顶面凹字（竖排 90°，放在屏幕开窗右侧窄条区）
            translate([pcb_x0 + scr_x0 + scr_w + 2.0, pcb_y0 + 22, cover_h - cp_text_h])
                rotate([0, 0, -90])
                    linear_extrude(cp_text_h + 0.1)
                        text(cp_text, size=cp_text_size,
                             font="Liberation Sans:style=Bold");
        }
    }

    // 屏幕开窗唇边（顶板内侧，向下压住屏幕边缘防止顶起 PCB）
    difference() {
        translate([pcb_x0+scr_x0-scr_rim, pcb_y0+scr_y0-scr_rim, above - 1.2])
            cube([scr_w+2*scr_rim, scr_h+2*scr_rim, 1.2]);
        translate([pcb_x0+scr_x0, pcb_y0+scr_y0, above - 1.3])
            cube([scr_w, scr_h, 1.4]);
    }
}

// ============================================================
// 输出
// ============================================================
if (part == "bottom") {
    case_bottom();
    pcb_ghost();
} else if (part == "top") {
    case_top();
    pcb_ghost();
} else {
    case_bottom();
    pcb_ghost();
    translate([0, 0, bottom_h + 0.2])   // 装配预览：上盖合拢
        case_top();
}