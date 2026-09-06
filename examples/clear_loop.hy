use sdl::{Window, Event, create_vulkan, quit};
use vk::{Context, from_window, init, shutdown, available};
use clock::{sleep_ms};
use io::{stdout, write};
use string::{format, to_bytes};

fn must_unit(Result r) {
    match r {
        Result::Ok(_) => {},
        Result::Err(_) => panic "expected Ok",
    };
}

fn is_quit(Event ev) -> bool {
    return match ev {
        Event::Quit => true,
        default => false,
    };
}

fn main() {
    must_unit(init());
    if available() == false {
        write(stdout(), to_bytes(format("%s", "skip: no vulkan icd/device\n")));
        shutdown();
        quit();
        return;
    }
    let win_r = create_vulkan("coil-vulkan clear", 320, 240);
    let win = match win_r {
        Result::Ok(w) => w,
        Result::Err(_) => {
            write(stdout(), to_bytes(format("%s", "skip: sdl vulkan window (need display + ICD)\n")));
            shutdown();
            quit();
            return;
        },
    };
    let ctx_r = from_window(win.handle);
    let ctx = match ctx_r {
        Result::Ok(c) => c,
        Result::Err(_) => {
            write(stdout(), to_bytes(format("%s", "skip: vulkan context\n")));
            win.drop();
            shutdown();
            quit();
            return;
        },
    };
    let frames = 0;
    while frames < 8 {
        match win.poll() {
            Result::Ok(ev) => {
                if is_quit(ev) {
                    break;
                }
            },
            Result::Err(_) => {
                break;
            },
        };
        let g = (frames * 20) % 256;
        match ctx.clear_present(32, g, 96, 255) {
            Result::Ok(_) => {},
            Result::Err(_) => {
                break;
            },
        };
        sleep_ms(16);
        frames = frames + 1;
    }
    ctx.drop();
    win.drop();
    shutdown();
    quit();
    write(stdout(), to_bytes(format("%s", "ok\n")));
}
