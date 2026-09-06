// Userland Vulkan present — FFI shim over native/libvk. Window/WSI via coil-sdl.

extern "vk" {
    fn coil_vk_init() -> int;
    fn coil_vk_shutdown();
    fn coil_vk_last_error() -> string;
    fn coil_vk_available() -> int;
    fn coil_vk_context_from_sdl(int sdl_win) -> int;
    fn coil_vk_context_free(int handle);
    fn coil_vk_width(int handle) -> int;
    fn coil_vk_height(int handle) -> int;
    fn coil_vk_clear_present(int handle, int r, int g, int b, int a) -> int;
    fn coil_vk_rgba_begin(int handle, int w, int h) -> int;
    fn coil_vk_rgba_push(int handle, int r, int g, int b, int a) -> int;
    fn coil_vk_rgba_finish(int handle) -> int;
    fn coil_vk_draw_triangle(int handle) -> int;
    fn coil_vk_draw_quad(int handle, int r, int g, int b, int a) -> int;
    fn coil_vk_set_present_mode(int handle, int mode) -> int;
    fn coil_vk_set_vsync(int handle, int enabled) -> int;
    fn coil_vk_present_mode(int handle) -> int;
}

enum VkError {
    Init,
    Instance,
    Device,
    Surface,
    Swapchain,
    Present,
    Invalid,
    Unavailable,
}

enum PresentMode {
    Immediate,
    Mailbox,
    Fifo,
}

class Context {
    pub handle: int,
}

fn err_from_code(int code) -> VkError {
    if code == -1 {
        return VkError::Init;
    }
    if code == -2 {
        return VkError::Instance;
    }
    if code == -3 {
        return VkError::Device;
    }
    if code == -4 {
        return VkError::Surface;
    }
    if code == -5 {
        return VkError::Swapchain;
    }
    if code == -6 {
        return VkError::Present;
    }
    if code == -8 {
        return VkError::Unavailable;
    }
    return VkError::Invalid;
}

fn check_rc(int rc) -> Result<(), VkError> {
    if rc < 0 {
        raise err_from_code(rc);
    }
    return ();
}

fn last_error() -> string {
    return coil_vk_last_error();
}

fn init() -> Result<(), VkError> {
    check_rc(coil_vk_init())?;
    return ();
}

fn shutdown() {
    coil_vk_shutdown();
}

fn available() -> bool {
    return coil_vk_available() != 0;
}

fn from_window(int sdl_win) -> Result<Context, VkError> {
    if sdl_win == 0 {
        raise VkError::Invalid;
    }
    let h = coil_vk_context_from_sdl(sdl_win);
    if h < 0 {
        raise err_from_code(h);
    }
    if h == 0 {
        raise VkError::Unavailable;
    }
    return new Context(h);
}

impl Context {
    fn drop() {
        if self.handle != 0 {
            coil_vk_context_free(self.handle);
            self.handle = 0;
        }
    }

    pub fn width() -> Result<int, VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        let w = coil_vk_width(self.handle);
        if w < 0 {
            raise err_from_code(w);
        }
        return w;
    }

    pub fn height() -> Result<int, VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        let h = coil_vk_height(self.handle);
        if h < 0 {
            raise err_from_code(h);
        }
        return h;
    }

    pub fn clear_present(int r, int g, int b, int a) -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        check_rc(coil_vk_clear_present(self.handle, r, g, b, a))?;
        return ();
    }

    pub fn rgba_begin(int w, int h) -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        check_rc(coil_vk_rgba_begin(self.handle, w, h))?;
        return ();
    }

    pub fn rgba_push(int r, int g, int b, int a) -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        check_rc(coil_vk_rgba_push(self.handle, r, g, b, a))?;
        return ();
    }

    pub fn rgba_finish() -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        check_rc(coil_vk_rgba_finish(self.handle))?;
        return ();
    }

    pub fn present_rgba(Vec<byte> pixels, int w, int h) -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        let n = pixels.len();
        if n != w * h * 4 {
            raise VkError::Invalid;
        }
        self.rgba_begin(w, h)?;
        let i = 0;
        while i < n {
            let r = pixels[i] as int;
            let g = pixels[i + 1] as int;
            let b = pixels[i + 2] as int;
            let a = pixels[i + 3] as int;
            self.rgba_push(r, g, b, a)?;
            i = i + 4;
        }
        self.rgba_finish()?;
        return ();
    }

    pub fn draw_triangle() -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        check_rc(coil_vk_draw_triangle(self.handle))?;
        return ();
    }

    pub fn draw_quad(int r, int g, int b, int a) -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        check_rc(coil_vk_draw_quad(self.handle, r, g, b, a))?;
        return ();
    }

    pub fn present_mode() -> Result<PresentMode, VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        let m = coil_vk_present_mode(self.handle);
        if m < 0 {
            raise err_from_code(m);
        }
        if m == 0 {
            return PresentMode::Immediate;
        }
        if m == 1 {
            return PresentMode::Mailbox;
        }
        return PresentMode::Fifo;
    }

    pub fn set_present_mode(PresentMode mode) -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        let n = 2;
        match mode {
            PresentMode::Immediate => {
                n = 0;
            },
            PresentMode::Mailbox => {
                n = 1;
            },
            PresentMode::Fifo => {
                n = 2;
            },
        };
        check_rc(coil_vk_set_present_mode(self.handle, n))?;
        return ();
    }

    pub fn set_vsync(bool enabled) -> Result<(), VkError> {
        if self.handle == 0 {
            raise VkError::Invalid;
        }
        let flag = 0;
        if enabled {
            flag = 1;
        }
        check_rc(coil_vk_set_vsync(self.handle, flag))?;
        return ();
    }
}
