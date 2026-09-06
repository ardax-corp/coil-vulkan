use sdl::{Window, Event, create_vulkan, quit, ticks_ms};
use vk::{Context, from_window, init, shutdown, available};
use clock::{mono_nanos};
use env::{var};
use io::{stdout, write};
use string::{format, to_bytes};

fn must_unit(Result r) {
    match r {
        Result::Ok(_) => {},
        Result::Err(_) => panic "expected Ok",
    };
}

fn parse_digits(string s) -> int {
    let bs = to_bytes(s);
    let n = 0;
    let i = 0;
    let any = false;
    while i < bs.len() {
        let c = bs[i] as int;
        if c < 48 || c > 57 {
            return 0;
        }
        n = n * 10 + (c - 48);
        any = true;
        i = i + 1;
    }
    if any {
        return n;
    }
    return 0;
}

fn env_int(string key, int fallback) -> int {
    return match var(key) {
        Result::Ok(s) => {
            let n = parse_digits(s);
            if n > 0 {
                return n;
            }
            return fallback;
        },
        Result::Err(_) => fallback,
    };
}

fn is_ci() -> bool {
    return match var("CI") {
        Result::Ok(_) => true,
        Result::Err(_) => false,
    };
}

fn is_quad_name(string s) -> bool {
    let bs = to_bytes(s);
    if bs.len() != 4 {
        return false;
    }
    if (bs[0] as int) != 113 {
        return false;
    }
    if (bs[1] as int) != 117 {
        return false;
    }
    if (bs[2] as int) != 97 {
        return false;
    }
    if (bs[3] as int) != 100 {
        return false;
    }
    return true;
}

fn use_quad() -> bool {
    return match var("COIL_VK_MODE") {
        Result::Ok(s) => is_quad_name(s),
        Result::Err(_) => false,
    };
}

fn is_quit_event(Event ev) -> bool {
    return match ev {
        Event::Quit => true,
        Event::KeyDown(code) => code == 41 || code == 20,
        default => false,
    };
}

fn drain_quit(Window win) -> bool {
    let n = 0;
    while n < 16 {
        match win.poll() {
            Result::Ok(ev) => {
                if is_quit_event(ev) {
                    return true;
                }
                match ev {
                    Event::None => {
                        return false;
                    },
                    default => {},
                };
            },
            Result::Err(_) => {
                return true;
            },
        };
        n = n + 1;
    }
    return false;
}

fn fps_tenths(int frames, int dt_ms) -> int {
    if dt_ms <= 0 {
        return 0;
    }
    return (frames * 10000) / dt_ms;
}

fn fps_text(int frames, int dt_ms) -> string {
    let t = fps_tenths(frames, dt_ms);
    let whole = t / 10;
    let frac = t % 10;
    if frac < 0 {
        frac = 0 - frac;
    }
    return format("%i.%i", whole, frac);
}

fn log_line(string s) {
    write(stdout(), to_bytes(s));
}

fn report_fps(Window win, string mode, int frames, int avg_ms, int last_ms) {
    let avg = fps_text(frames, avg_ms);
    let last = fps_text(1, last_ms);
    log_line(format("fps avg=%s last=%s frame=%i\n", avg, last, frames));
    match win.set_title(format("coil-vulkan %s  %s fps", mode, avg)) {
        Result::Ok(_) => {},
        Result::Err(_) => {},
    };
}

fn main() {
    must_unit(init());
    if available() == false {
        log_line(format("%s", "skip: no vulkan icd/device\n"));
        shutdown();
        quit();
        return;
    }

    let ci = is_ci();
    let quad = use_quad();
    let mode = "triangle";
    if quad {
        mode = "quad";
    }
    let w = 640;
    let h = 480;
    let max_frames = 180;
    let max_ms = 8000;
    if ci {
        w = 96;
        h = 64;
        max_frames = 8;
        max_ms = 2000;
    }
    w = env_int("COIL_VK_WIDTH", w);
    h = env_int("COIL_VK_HEIGHT", h);
    max_frames = env_int("COIL_VK_FRAMES", max_frames);
    let seconds = env_int("COIL_VK_SECONDS", 0);
    if seconds > 0 {
        max_ms = seconds * 1000;
    }

    let win_r = create_vulkan(format("coil-vulkan %s", mode), w, h);
    let win = match win_r {
        Result::Ok(v) => v,
        Result::Err(_) => {
            log_line(format("%s", "skip: sdl vulkan window (need display + ICD)\n"));
            shutdown();
            quit();
            return;
        },
    };
    let ctx_r = from_window(win.handle);
    let ctx = match ctx_r {
        Result::Ok(c) => c,
        Result::Err(_) => {
            log_line(format("%s", "skip: vulkan context\n"));
            win.drop();
            shutdown();
            quit();
            return;
        },
    };
    if ci == false {
        match ctx.set_vsync(false) {
            Result::Ok(_) => {},
            Result::Err(_) => {},
        };
    }

    log_line(format("draw %s win=%ix%i frames=%i\n", mode, w, h, max_frames));

    let t0_ns = mono_nanos();
    let t0_ms = ticks_ms();
    let last_ms = t0_ms;
    let last_report_ms = t0_ms;
    let frames = 0;
    let last_dt_ms = 0;
    while frames < max_frames {
        if drain_quit(win) {
            break;
        }
        let now_ms = ticks_ms();
        if now_ms - t0_ms >= max_ms {
            break;
        }
        let drew = true;
        if quad {
            let g = (frames * 3) % 256;
            match ctx.draw_quad(32, g, 160, 255) {
                Result::Ok(_) => {},
                Result::Err(_) => {
                    drew = false;
                },
            };
        } else {
            match ctx.draw_triangle() {
                Result::Ok(_) => {},
                Result::Err(_) => {
                    drew = false;
                },
            };
        }
        if drew == false {
            break;
        }
        now_ms = ticks_ms();
        last_dt_ms = now_ms - last_ms;
        last_ms = now_ms;
        frames = frames + 1;
        if now_ms - last_report_ms >= 1000 {
            report_fps(win, mode, frames, now_ms - t0_ms, last_dt_ms);
            last_report_ms = now_ms;
        }
    }

    let elapsed_ms = ticks_ms() - t0_ms;
    let elapsed_ns = mono_nanos() - t0_ns;
    if elapsed_ns > 0 {
        let from_ns = elapsed_ns / 1000000;
        if from_ns > 0 {
            elapsed_ms = from_ns;
        }
    }
    report_fps(win, mode, frames, elapsed_ms, last_dt_ms);
    log_line(format("elapsed_ms=%i ticks_ms=%i\n", elapsed_ms, ticks_ms()));

    ctx.drop();
    win.drop();
    shutdown();
    quit();
    log_line(format("%s", "ok\n"));
}
