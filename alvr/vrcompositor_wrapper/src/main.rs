#[cfg(target_os = "linux")]
fn main() {
    let argv0 = std::env::args().next().unwrap();
    // location of the ALVR vulkan layer manifest
    let layer_path = match std::fs::read_link(&argv0) {
        Ok(path) => path
            .parent()
            .unwrap()
            .join("../../share/vulkan/explicit_layer.d"),
        Err(err) => panic!("Failed to read vrcompositor symlink: {err}"),
    };
    unsafe {
        std::env::set_var("VK_LAYER_PATH", layer_path);
        // Vulkan < 1.3.234
        std::env::set_var("VK_INSTANCE_LAYERS", "VK_LAYER_ALVR_capture");
        std::env::set_var("DISABLE_VK_LAYER_VALVE_steam_fossilize_1", "1");
        std::env::set_var("DISABLE_MANGOHUD", "1");
        std::env::set_var("DISABLE_VKBASALT", "1");
        std::env::set_var("DISABLE_OBS_VKCAPTURE", "1");
        // Vulkan >= 1.3.234
        std::env::set_var(
            "VK_LOADER_LAYERS_ENABLE",
            "VK_LAYER_ALVR_capture,VK_LAYER_MESA_device_select",
        );
        std::env::set_var("VK_LOADER_LAYERS_DISABLE", "*");
    }
    if std::env::var("WAYLAND_DISPLAY").is_ok() {
        let drm_lease_shim_path = match std::fs::read_link(&argv0) {
            Ok(path) => path.parent().unwrap().join("alvr_drm_lease_shim.so"),
            Err(err) => panic!("Failed to read vrcompositor symlink: {err}"),
        };
        unsafe {
            std::env::set_var("LD_PRELOAD", drm_lease_shim_path);
            std::env::set_var(
                "ALVR_SESSION_JSON",
                alvr_filesystem::filesystem_layout_invalid()
                    .session()
                    .to_string_lossy()
                    .to_string(),
            );
        }
    }

    let real = std::path::PathBuf::from(argv0 + ".real");
    let program = compositor_path(&real).unwrap_or_else(|err| {
        eprintln!("Cannot prepare vrcompositor alias: {err}");
        real
    });
    let err = exec::execvp(program, std::env::args_os());
    println!("Failed to run vrcompositor {err}");
}

#[cfg(not(target_os = "linux"))]
fn main() {}

// SteamVR can reject the executable name vrcompositor.real with error 303.
// Keep the dashboard's backup path intact and exec the ELF under its own name.
#[cfg(target_os = "linux")]
fn compositor_path(real: &std::path::Path) -> std::io::Result<std::path::PathBuf> {
    use std::{fs, io::Read, os::unix::fs::symlink, path::Path};

    let mut magic = [0; 4];
    fs::File::open(real)?.read_exact(&mut magic)?;
    if magic != *b"\x7fELF" {
        // Existing launcher scripts can resolve siblings relative to $0.
        return Ok(real.to_owned());
    }

    let dir = real.with_file_name("alvr-compositor");
    match fs::create_dir(&dir) {
        Ok(()) => (),
        Err(e)
            if e.kind() == std::io::ErrorKind::AlreadyExists
                && dir.symlink_metadata()?.is_dir() =>
        {
            ()
        }
        Err(e) => return Err(e),
    }
    let alias = dir.join("vrcompositor");
    let target = Path::new("../vrcompositor.real");
    match symlink(target, &alias) {
        Ok(()) => (),
        Err(e)
            if e.kind() == std::io::ErrorKind::AlreadyExists
                && fs::read_link(&alias)? == target =>
        {
            ()
        }
        Err(e) => return Err(e),
    }
    Ok(alias)
}

#[cfg(all(test, target_os = "linux"))]
mod tests {
    use std::fs;

    #[test]
    fn alias_preserves_scripts_and_never_replaces_unrelated_files() {
        let root = std::env::temp_dir().join(format!("alvr-wrapper-{}", std::process::id()));
        fs::create_dir(&root).unwrap();
        let real = root.join("vrcompositor.real");
        fs::write(&real, b"#!/bin/sh\n").unwrap();
        assert_eq!(super::compositor_path(&real).unwrap(), real);

        fs::write(&real, b"\x7fELF").unwrap();
        let alias = super::compositor_path(&real).unwrap();
        assert_eq!(alias.file_name().unwrap(), "vrcompositor");
        assert_eq!(
            fs::canonicalize(&alias).unwrap(),
            fs::canonicalize(&real).unwrap()
        );
        assert_eq!(super::compositor_path(&real).unwrap(), alias);

        fs::remove_file(&alias).unwrap();
        fs::write(&alias, b"unrelated").unwrap();
        assert!(super::compositor_path(&real).is_err());
        assert_eq!(fs::read(&alias).unwrap(), b"unrelated");
        fs::remove_dir_all(root).unwrap();
    }
}
