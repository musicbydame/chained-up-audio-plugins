use std::process::Command;
use std::time::Instant;

use crate::models::{AuvalReport, BuildReport, Catalog, CatalogPlugin};
use crate::paths;

pub fn run_auval(plugin: &CatalogPlugin) -> Result<AuvalReport, String> {
    let args = [
        "-v",
        plugin.au_type.as_str(),
        plugin.au_sub_type.as_str(),
        plugin.manufacturer.as_str(),
    ];
    let cmd_str = format!("auval {}", args.join(" "));
    let start = Instant::now();
    let out = Command::new("/usr/bin/auval")
        .args(args)
        .output()
        .map_err(|e| format!("Failed to launch auval: {e}"))?;
    let duration_ms = start.elapsed().as_millis() as u64;

    let stdout = String::from_utf8_lossy(&out.stdout);
    let stderr = String::from_utf8_lossy(&out.stderr);
    let combined = if stderr.trim().is_empty() {
        stdout.to_string()
    } else {
        format!("{stdout}\n{stderr}")
    };

    let code = out.status.code().unwrap_or(-1);
    let passed = out.status.success() && combined.contains("AU VALIDATION SUCCEEDED");

    Ok(AuvalReport {
        plugin_id: plugin.id.clone(),
        product_name: plugin.product_name.clone(),
        command: cmd_str,
        passed,
        exit_code: code,
        duration_ms,
        output: combined,
    })
}

fn find_cmake_bin() -> &'static str {
    if std::path::Path::new("/opt/homebrew/bin/cmake").exists() {
        "/opt/homebrew/bin/cmake"
    } else if std::path::Path::new("/usr/local/bin/cmake").exists() {
        "/usr/local/bin/cmake"
    } else {
        "cmake"
    }
}

pub fn ensure_cmake_configured(catalog: &Catalog) -> Result<(std::path::PathBuf, std::path::PathBuf), String> {
    let repo = paths::detect_repo_root()
        .ok_or_else(|| "Could not locate chained-up-audio-plugins repository root.".to_string())?;
    let build_dir = repo.join(&catalog.default_build_dir);
    if !build_dir.join("CMakeCache.txt").exists() {
        let cmake_bin = find_cmake_bin();
        let out = Command::new(cmake_bin)
            .current_dir(&repo)
            .args([
                "-S",
                ".",
                "-B",
                build_dir.to_string_lossy().as_ref(),
                "-DCMAKE_BUILD_TYPE=Release",
                "-DCHAINEDUP_BUILD_TESTS=OFF",
                "-DCHAINEDUP_INSTALL_PLUGINS=OFF",
            ])
            .output()
            .map_err(|e| format!("Failed to invoke cmake configure: {e}"))?;
        if !out.status.success() {
            let stderr = String::from_utf8_lossy(&out.stderr);
            let stdout = String::from_utf8_lossy(&out.stdout);
            return Err(format!("CMake configure failed:\n{stdout}\n{stderr}"));
        }
    }
    Ok((repo, build_dir))
}

pub fn build_plugin_local(
    catalog: &Catalog,
    plugin_id: Option<&str>,
) -> Result<BuildReport, String> {
    let (repo, build_dir) = ensure_cmake_configured(catalog)?;

    let mut args = vec![
        "--build".to_string(),
        build_dir.display().to_string(),
        "--parallel".to_string(),
    ];
    let mut target_label = None;

    if let Some(id) = plugin_id {
        let plugin = catalog
            .plugins
            .iter()
            .find(|p| p.id == id)
            .ok_or_else(|| format!("Unknown plugin id: {id}"))?;
        args.push("--target".to_string());
        if id == "seizmic-fx" {
            args.push("SeizmicFxVst3_VST3".to_string());
            args.push("SeizmicFxAu_AU".to_string());
        } else {
            args.push(format!("{}_All", plugin.cmake_target));
        }
        target_label = Some(plugin.cmake_target.clone());
    }

    let cmake_bin = find_cmake_bin();

    let cmd_str = format!("cmake {}", args.join(" "));
    let start = Instant::now();
    let out = Command::new(cmake_bin)
        .current_dir(&repo)
        .args(&args)
        .output()
        .map_err(|e| format!("Failed to invoke cmake: {e}"))?;
    let duration_ms = start.elapsed().as_millis() as u64;

    let stdout = String::from_utf8_lossy(&out.stdout);
    let stderr = String::from_utf8_lossy(&out.stderr);
    let combined = if stderr.trim().is_empty() {
        stdout.to_string()
    } else {
        format!("{stdout}\n{stderr}")
    };

    Ok(BuildReport {
        target: target_label,
        command: cmd_str,
        succeeded: out.status.success(),
        exit_code: out.status.code().unwrap_or(-1),
        duration_ms,
        output: combined,
    })
}
