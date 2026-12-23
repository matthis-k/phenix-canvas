//! What the shell sees when the app starts normally.
use canvas_app::{canvas_free_string, canvas_open, canvas_tools};
use canvas_standard::FOCUS_TOOLS;
use serde_json::Value;
use std::ffi::{CStr, CString};

#[test]
fn shell_offers_only_focus_tools_shortcuts_and_bindings() -> canvas_core::Result<()> {
    std::env::set_var("PHENIX_CANVAS_TOOLS", "focus");
    let path = std::env::temp_dir().join(format!("canvas-focus-catalog-{}.canvas", std::process::id()));
    let file = CString::new(path.to_str().ok_or("invalid test path")?)?;
    // SAFETY: `file` stays alive and NUL-terminated for the call.
    assert!(unsafe { canvas_open(file.as_ptr()) });
    let raw = canvas_tools();
    assert!(!raw.is_null());
    // SAFETY: The checked string is owned here, read once and released once.
    let catalog: Value = unsafe {
        let parsed = serde_json::from_slice(CStr::from_ptr(raw).to_bytes());
        canvas_free_string(raw);
        parsed?
    };
    let _ = std::fs::remove_file(&path);
    let tools: Vec<_> = catalog["tools"].as_array().ok_or("no tools")?.iter().filter_map(|t| t["id"].as_str()).collect();
    assert_eq!(tools, FOCUS_TOOLS);
    let tagged = |tag: &str| {
        let has = |t: &&Value| t["tags"].as_array().is_some_and(|tags| tags.iter().any(|x| x == tag));
        catalog["tools"].as_array().into_iter().flatten().filter(has).count()
    };
    assert_eq!((tagged("brush"), tagged("eraser"), tagged("view")), (4, 1, 2));
    let sidebar: Value = serde_json::from_str(catalog["default_sidebar"].as_str().ok_or("no sidebar")?)?;
    assert_eq!((&sidebar[0]["tag"], &sidebar[1]), (&"brush".into(), &"phenix.ink.eraser".into()));
    for binding in canvas_standard::desktop_input_profile() {
        assert!(binding.target.starts_with("app.") || FOCUS_TOOLS.contains(&binding.target.as_str()), "{}", binding.target);
    }
    Ok(())
}
