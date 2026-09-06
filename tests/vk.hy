use vk::{Context, PresentMode, VkError, init, shutdown, available, from_window, last_error};

fn must_unit(Result r) {
    match r {
        Result::Ok(_) => {},
        Result::Err(_) => panic "expected Ok",
    };
}

fn expect_invalid_unit(Result r) {
    match r {
        Result::Ok(_) => panic "expected Invalid",
        Result::Err(e) => match e {
            VkError::Invalid => {},
            default => panic "expected Invalid",
        },
    };
}

fn expect_unavailable_or_surface(Result r) {
    match r {
        Result::Ok(_) => panic "expected err",
        Result::Err(e) => match e {
            VkError::Unavailable => {},
            VkError::Surface => {},
            VkError::Invalid => {},
            default => panic "expected Unavailable/Surface",
        },
    };
}

test("init and available do not panic") {
    must_unit(init());
    let _ok = available();
    let _err = last_error();
    shutdown();
}

test("zero window is Invalid or Unavailable") {
    must_unit(init());
    expect_unavailable_or_surface(from_window(0));
    shutdown();
}

test("dropped context is Invalid") {
    must_unit(init());
    let ctx = new Context(0);
    expect_invalid_unit(ctx.clear_present(0, 0, 0, 255));
    expect_invalid_unit(ctx.draw_triangle());
    expect_invalid_unit(ctx.draw_quad(255, 0, 0, 255));
    expect_invalid_unit(ctx.set_vsync(false));
    expect_invalid_unit(ctx.set_present_mode(PresentMode::Fifo));
    match ctx.width() {
        Result::Ok(_) => panic "expected Invalid",
        Result::Err(e) => match e {
            VkError::Invalid => {},
            default => panic "expected Invalid",
        },
    };
    match ctx.present_mode() {
        Result::Ok(_) => panic "expected Invalid",
        Result::Err(e) => match e {
            VkError::Invalid => {},
            default => panic "expected Invalid",
        },
    };
    ctx.drop();
    shutdown();
}

test("wrong rgba length is Invalid") {
    must_unit(init());
    let ctx = new Context(0);
    let px: Vec<byte> = Vec::new();
    px.push(1 as byte);
    expect_invalid_unit(ctx.present_rgba(px, 4, 4));
    expect_invalid_unit(ctx.rgba_begin(4, 4));
    expect_invalid_unit(ctx.rgba_push(0, 0, 0, 255));
    expect_invalid_unit(ctx.rgba_finish());
    ctx.drop();
    shutdown();
}
