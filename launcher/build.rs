const MANIFEST: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v3">
    <security>
      <requestedPrivileges>
        <requestedExecutionLevel level="asInvoker" uiAccess="false"/>
      </requestedPrivileges>
    </security>
  </trustInfo>
  <compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1">
    <application>
      <supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/>
    </application>
  </compatibility>
  <application xmlns="urn:schemas-microsoft-com:asm.v3">
    <windowsSettings>
      <dpiAware xmlns="http://schemas.microsoft.com/SMI/2005/WindowsSettings">true/pm</dpiAware>
      <dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2, PerMonitor</dpiAwareness>
    </windowsSettings>
  </application>
</assembly>"#;

fn main() {
    println!("cargo:rerun-if-changed=ui/iv6.ico");
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-changed=Cargo.toml");
    if std::env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("windows") {
        return;
    }
    let version = env!("CARGO_PKG_VERSION");
    // Releases are named 1.0, 1.1 and 1.1.1. A final zero is left out.
    let short = version.strip_suffix(".0").unwrap_or(version);
    winresource::WindowsResource::new()
        .set_icon("ui/iv6.ico")
        .set_manifest(MANIFEST)
        .set("CompanyName", "ItsDeeezy")
        .set("ProductName", "Project IV6 Launcher")
        .set("FileDescription", "Project IV6 Launcher")
        .set("InternalName", "iv6-launcher")
        .set("OriginalFilename", &format!("IV6-Launcher-{short}.exe"))
        .set("ProductVersion", version)
        .set("FileVersion", version)
        .compile()
        .expect("Failed to embed the Project IV6 Windows resources");
}
