use std::collections::{HashMap, HashSet};
use std::fs;
use std::process::Command;

use base64::engine::general_purpose::{STANDARD as BASE64, URL_SAFE_NO_PAD as BASE64URL};
use base64::Engine;
use chrono::{DateTime, Duration, Utc};
use ed25519_dalek::{Signature, Signer, SigningKey, Verifier, VerifyingKey};
use rand::rngs::OsRng;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};

use crate::models::{Catalog, DevEntitlement, EntitlementInfo, EntitlementTier, LicenseSummary};
use crate::paths;

const MACHINE_SALT: &str = "chained-up-audio-hub::machine-v1::";
pub const ISSUER_EMAIL: &str = "musicbydame.us@gmail.com";

/// 32-byte Ed25519 public key corresponding to Dame's local signing key (~/.config/chained-up-hub-dev/dev.key).
/// Safe to embed in the repo and distributed apps — cannot mint keys, only verify them.
pub const EMBEDDED_PUBLIC_KEY_HEX: &str =
    "99a0aa07faad8af324eb6b972ea3684892ed9242e2f072325312ea18ca2f64f3";

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct LicenseEntitlementRecord {
    pub product_id: String,
    pub tier: String,
    pub expires_at: Option<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct LicensePayload {
    pub license_id: String,
    pub owner_email: String,
    pub machine_id: String,
    pub issued_at: String,
    pub entitlements: Vec<LicenseEntitlementRecord>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct SignedLicenseFile {
    pub schema_version: u32,
    pub payload: LicensePayload,
    pub signature: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct EmailLifetimeLicenseFile {
    pub schema_version: u32,
    pub grant_type: String,
    pub owner_email: String,
    pub scope: String,
    pub issued_at: String,
    pub grant_code: String,
    pub signature: String,
}

/// The plug-ins' suite trial (trial.json, started from a plug-in's lock overlay), for display.
/// The plug-ins check its Mac-bound seal themselves; the Hub only reports the dates.
pub fn plugin_trial_entitlement() -> Option<EntitlementInfo> {
    let text = fs::read_to_string(paths::app_support_dir().join("trial.json")).ok()?;
    let v: serde_json::Value = serde_json::from_str(&text).ok()?;
    let ends = DateTime::<Utc>::from_timestamp_millis(v.get("started_ms")?.as_i64()?)? + Duration::days(14);
    let left_ms = (ends - Utc::now()).num_milliseconds();
    Some(EntitlementInfo {
        tier: if left_ms > 0 { EntitlementTier::Trial } else { EntitlementTier::Expired },
        expires_at: Some(ends.to_rfc3339()),
        days_remaining: Some(if left_ms > 0 { (left_ms + 86_399_999) / 86_400_000 } else { 0 }),
    })
}

pub fn is_dev_mode() -> bool {
    cfg!(feature = "local-dev")
}

pub fn normalize_email(email: &str) -> String {
    email.trim().to_ascii_lowercase()
}

pub fn email_lifetime_message(email: &str, scope: &str) -> String {
    format!("cua-v2|lifetime|{}|{}", normalize_email(email), scope.trim().to_ascii_lowercase())
}

/// Deterministic machine fingerprint derived from macOS IOPlatformUUID + SHA-256 + salt.
pub fn compute_machine_id() -> String {
    let raw_uuid = read_macos_platform_uuid().unwrap_or_else(|| {
        let host = Command::new("/bin/hostname")
            .output()
            .ok()
            .and_then(|o| String::from_utf8(o.stdout).ok())
            .unwrap_or_else(|| "unknown-mac".to_string());
        format!("fallback-{}", host.trim())
    });

    let mut hasher = Sha256::new();
    hasher.update(MACHINE_SALT.as_bytes());
    hasher.update(raw_uuid.as_bytes());
    hex::encode(hasher.finalize())
}

pub fn short_machine_id(full_hex: &str) -> String {
    let upper = full_hex.to_ascii_uppercase();
    let a = upper.get(0..4).unwrap_or("0000");
    let b = upper.get(4..8).unwrap_or("0000");
    let c = upper.get(8..12).unwrap_or("0000");
    format!("CUA-{a}-{b}-{c}")
}

fn read_macos_platform_uuid() -> Option<String> {
    let output = Command::new("/usr/sbin/ioreg")
        .args(["-rd1", "-c", "IOPlatformExpertDevice"])
        .output()
        .ok()?;
    let text = String::from_utf8_lossy(&output.stdout);
    for line in text.lines() {
        if line.contains("IOPlatformUUID") {
            let parts: Vec<&str> = line.split('"').collect();
            if parts.len() >= 4 {
                let uuid = parts[3].trim();
                if !uuid.is_empty() {
                    return Some(uuid.to_string());
                }
            }
        }
    }
    None
}

/// Load or create Dame's Ed25519 signing key outside the repo (~/.config/chained-up-hub-dev/dev.key).
pub fn load_or_create_dev_signing_key() -> Result<SigningKey, String> {
    let key_path = paths::dev_key_path();
    if key_path.exists() {
        let raw = fs::read_to_string(&key_path)
            .map_err(|e| format!("Failed to read signing key: {e}"))?;
        let bytes = hex::decode(raw.trim())
            .map_err(|e| format!("Corrupt signing key hex: {e}"))?;
        if bytes.len() != 32 {
            return Err("Invalid signing key length".to_string());
        }
        let mut arr = [0u8; 32];
        arr.copy_from_slice(&bytes);
        return Ok(SigningKey::from_bytes(&arr));
    }

    if let Some(parent) = key_path.parent() {
        fs::create_dir_all(parent)
            .map_err(|e| format!("Failed to create key dir: {e}"))?;
    }
    let key = SigningKey::generate(&mut OsRng);
    fs::write(&key_path, hex::encode(key.to_bytes()))
        .map_err(|e| format!("Failed to save signing key: {e}"))?;

    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        let _ = fs::set_permissions(&key_path, fs::Permissions::from_mode(0o600));
    }
    Ok(key)
}

pub fn dev_public_key_hex() -> Result<String, String> {
    let key = load_or_create_dev_signing_key()?;
    Ok(hex::encode(key.verifying_key().to_bytes()))
}

fn embedded_verifying_key() -> Result<VerifyingKey, String> {
    if EMBEDDED_PUBLIC_KEY_HEX != "0000000000000000000000000000000000000000000000000000000000000000" {
        let bytes = hex::decode(EMBEDDED_PUBLIC_KEY_HEX)
            .map_err(|e| format!("Invalid embedded public key hex: {e}"))?;
        let arr: [u8; 32] = bytes
            .try_into()
            .map_err(|_| "Invalid embedded public key length".to_string())?;
        return VerifyingKey::from_bytes(&arr)
            .map_err(|e| format!("Invalid embedded Ed25519 public key: {e}"));
    }
    let signing = load_or_create_dev_signing_key()?;
    Ok(signing.verifying_key())
}

/// Activation server (server/activation): mints CUAP- codes and trades them for the Ed25519 signature.
pub const ACTIVATION_URL: &str = "https://chained-up-activation.chainedupaudio.workers.dev";

/// POSTs JSON to the activation server with the system curl; the server's `error` comes back as Err.
fn activation_post(path: &str, body: serde_json::Value, admin_token: Option<&str>) -> Result<serde_json::Value, String> {
    use std::io::Write;
    use std::process::Stdio;
    let url = format!("{ACTIVATION_URL}{path}");
    let mut cmd = Command::new("/usr/bin/curl");
    cmd.args(["-sS", "--max-time", "20", "-X", "POST", "-H", "Content-Type: application/json", "--data-binary", "@-"]);
    if let Some(t) = admin_token {
        cmd.args(["-H", &format!("Authorization: Bearer {t}")]);
    }
    let mut child = cmd
        .arg(&url)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("Failed to run curl: {e}"))?;
    child
        .stdin
        .take()
        .ok_or("curl has no stdin")?
        .write_all(body.to_string().as_bytes())
        .map_err(|e| format!("Failed to send request: {e}"))?;
    let out = child.wait_with_output().map_err(|e| format!("curl failed: {e}"))?;
    if !out.status.success() {
        return Err("Couldn't reach the activation server. Check your internet connection and try again.".to_string());
    }
    let v: serde_json::Value = serde_json::from_slice(&out.stdout)
        .map_err(|_| "The activation server sent an unexpected reply.".to_string())?;
    match v.get("error").and_then(|e| e.as_str()) {
        Some(e) => Err(e.to_string()),
        None => Ok(v),
    }
}

/// Issue an email-bound lifetime activation code (`CUAP-...`).
pub fn issue_email_lifetime_code(email: &str) -> Result<String, String> {
    let norm = normalize_email(email);
    if !norm.contains('@') || !norm.contains('.') {
        return Err("Enter a valid email address.".to_string());
    }
    let token = fs::read_to_string(paths::admin_token_path())
        .map_err(|e| format!("Minting needs {}: {e}", paths::admin_token_path().display()))?;
    let reply = activation_post("/mint", serde_json::json!({ "email": norm }), Some(token.trim()))?;
    let code = reply["code"].as_str().ok_or("The activation server sent no code.")?.to_string();
    // no code leaves this Mac unrecorded: a failed write fails the issue
    record_issued_license(&paths::issued_licenses_path(), &norm, &code)?;
    Ok(code)
}

/// Appends one issued code to the ledger of every licence this generator has made.
pub fn record_issued_license(ledger: &std::path::Path, email: &str, code: &str) -> Result<(), String> {
    use std::io::Write;
    if let Some(parent) = ledger.parent() {
        fs::create_dir_all(parent).map_err(|e| format!("Failed to create licence ledger dir: {e}"))?;
    }
    let line = serde_json::json!({ "issued_at": Utc::now().to_rfc3339(), "email": email, "scope": "all", "code": code });
    let mut f = fs::OpenOptions::new()
        .create(true)
        .append(true)
        .open(ledger)
        .map_err(|e| format!("Failed to open licence ledger {}: {e}", ledger.display()))?;
    writeln!(f, "{line}").map_err(|e| format!("Failed to record issued licence: {e}"))
}

/// True if `sig` is Dame's Ed25519 signature of this email's lifetime grant (what the plug-ins check too).
pub fn verify_email_signature(email: &str, sig: &[u8]) -> bool {
    let Ok(arr) = <[u8; 64]>::try_from(sig) else { return false };
    let Ok(vk) = embedded_verifying_key() else { return false };
    vk.verify(email_lifetime_message(email, "all").as_bytes(), &Signature::from_bytes(&arr)).is_ok()
}

/// Verify an email-bound code and return its Ed25519 signature: a `CUAP-...` code is exchanged for it
/// with the activation server; a legacy `CUA2-...` code is the signature itself.
pub fn verify_email_lifetime_code(email: &str, code: &str) -> Result<Vec<u8>, String> {
    let norm = normalize_email(email);
    if !norm.contains('@') || !norm.contains('.') {
        return Err("Enter the email address associated with this license key.".to_string());
    }
    let trimmed = code.trim();
    if trimmed.to_ascii_uppercase().starts_with("CUAP-") {
        let reply = activation_post("/activate", serde_json::json!({ "email": norm, "code": trimmed }), None)?;
        let sig = reply["signature"]
            .as_str()
            .and_then(|s| BASE64.decode(s).ok())
            .ok_or("The activation server sent an unexpected reply.")?;
        // never trust the reply blindly: it must be a real signature for this email
        return if verify_email_signature(&norm, &sig) {
            Ok(sig)
        } else {
            Err("The activation server sent an invalid license.".to_string())
        };
    }
    let payload = trimmed
        .strip_prefix("CUA2-")
        .or_else(|| trimmed.strip_prefix("cua2-"))
        .ok_or_else(|| "Invalid license code format (expected CUAP-...).".to_string())?;

    let sig_bytes = BASE64URL
        .decode(payload.trim())
        .map_err(|_| "Malformed license code.".to_string())?;
    let sig_arr: [u8; 64] = sig_bytes
        .try_into()
        .map_err(|_| "Invalid license signature length.".to_string())?;
    let sig = Signature::from_bytes(&sig_arr);
    let vk = embedded_verifying_key()?;
    let msg = email_lifetime_message(&norm, "all");
    vk.verify(msg.as_bytes(), &sig)
        .map_err(|_| "License key does not match this email address.".to_string())?;
    Ok(sig_arr.to_vec())
}

/// Activate an email-bound lifetime code (`CUAP-...` or legacy `CUA2-...`) on any Mac without needing the private key.
pub fn activate_email_lifetime_code(
    catalog: &Catalog,
    email: &str,
    code: &str,
) -> Result<LicenseSummary, String> {
    let norm = normalize_email(email);
    let sig_arr = verify_email_lifetime_code(&norm, code)?;
    let lic = EmailLifetimeLicenseFile {
        schema_version: 2,
        grant_type: "email_lifetime".to_string(),
        owner_email: norm,
        scope: "all".to_string(),
        issued_at: Utc::now().to_rfc3339(),
        grant_code: code.trim().to_ascii_uppercase(),
        signature: BASE64.encode(sig_arr),
    };
    let path = paths::license_file_path();
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent)
            .map_err(|e| format!("Failed to create App Support dir: {e}"))?;
    }
    let json = serde_json::to_string_pretty(&lic)
        .map_err(|e| format!("Failed to serialize license: {e}"))?;
    fs::write(&path, json).map_err(|e| format!("Failed to write {}: {e}", path.display()))?;

    let machine_id = compute_machine_id();
    let (summary, _) = evaluate_license(catalog, &machine_id);
    Ok(summary)
}

pub fn sign_payload(payload: &LicensePayload, signing_key: &SigningKey) -> Result<SignedLicenseFile, String> {
    let canonical = serde_json::to_vec(payload)
        .map_err(|e| format!("Failed to serialize license payload: {e}"))?;
    let sig = signing_key.sign(&canonical);
    Ok(SignedLicenseFile {
        schema_version: 1,
        payload: payload.clone(),
        signature: BASE64.encode(sig.to_bytes()),
    })
}

pub fn verify_signed_file(
    file: &SignedLicenseFile,
    verifying_key: &VerifyingKey,
    expected_machine_id: &str,
) -> (bool, bool, Option<String>) {
    if file.schema_version != 1 {
        return (false, false, Some(format!("Unsupported license schema v{}", file.schema_version)));
    }
    let Ok(sig_bytes) = BASE64.decode(file.signature.trim()) else {
        return (false, false, Some("Malformed base64 signature".to_string()));
    };
    let Ok(sig_arr): Result<[u8; 64], _> = sig_bytes.try_into() else {
        return (false, false, Some("Invalid Ed25519 signature length".to_string()));
    };
    let sig = Signature::from_bytes(&sig_arr);
    let Ok(canonical) = serde_json::to_vec(&file.payload) else {
        return (false, false, Some("Failed to canonicalize payload".to_string()));
    };

    if verifying_key.verify(&canonical, &sig).is_err() {
        return (
            false,
            file.payload.machine_id == expected_machine_id,
            Some("Signature verification failed".to_string()),
        );
    }

    let machine_ok = file.payload.machine_id == expected_machine_id;
    if !machine_ok {
        return (true, false, Some("License is bound to a different machine".to_string()));
    }

    (true, true, None)
}

pub fn evaluate_license(
    catalog: &Catalog,
    machine_id: &str,
) -> (LicenseSummary, HashMap<String, EntitlementInfo>) {
    let lic_path = paths::license_file_path();
    let lic_path_str = lic_path.display().to_string();

    let unique_products: Vec<String> = {
        let mut seen = HashSet::new();
        let mut out = Vec::new();
        for p in &catalog.plugins {
            if seen.insert(p.license_product_id.clone()) {
                out.push(p.license_product_id.clone());
            }
        }
        out
    };

    let mut map: HashMap<String, EntitlementInfo> = unique_products
        .iter()
        .map(|id| {
            (
                id.clone(),
                EntitlementInfo {
                    tier: EntitlementTier::Locked,
                    expires_at: None,
                    days_remaining: None,
                },
            )
        })
        .collect();

    if !lic_path.exists() {
        return (
            LicenseSummary {
                license_present: false,
                signature_valid: false,
                machine_match: false,
                error: None,
                license_id: None,
                owner_email: None,
                issued_at: None,
                license_path: lic_path_str,
                owned_count: 0,
                trial_count: 0,
                expired_count: 0,
                locked_count: unique_products.len(),
            },
            map,
        );
    }

    let raw = match fs::read_to_string(&lic_path) {
        Ok(r) => r,
        Err(e) => {
            return (
                LicenseSummary {
                    license_present: true,
                    signature_valid: false,
                    machine_match: false,
                    error: Some(format!("Unable to read license: {e}")),
                    license_id: None,
                    owner_email: None,
                    issued_at: None,
                    license_path: lic_path_str,
                    owned_count: 0,
                    trial_count: 0,
                    expired_count: 0,
                    locked_count: unique_products.len(),
                },
                map,
            );
        }
    };

    let verifying_key = match embedded_verifying_key() {
        Ok(k) => k,
        Err(e) => {
            return (
                LicenseSummary {
                    license_present: true,
                    signature_valid: false,
                    machine_match: false,
                    error: Some(e),
                    license_id: None,
                    owner_email: None,
                    issued_at: None,
                    license_path: lic_path_str,
                    owned_count: 0,
                    trial_count: 0,
                    expired_count: 0,
                    locked_count: unique_products.len(),
                },
                map,
            );
        }
    };

    // Schema v2: email-bound lifetime grant (works on any friend's Mac using embedded public key)
    if let Ok(v2) = serde_json::from_str::<EmailLifetimeLicenseFile>(&raw) {
        if v2.schema_version == 2 && v2.grant_type == "email_lifetime" {
            // the stored signature, not the code: re-checking a CUAP code would go online on every launch
            let verified = BASE64
                .decode(v2.signature.trim())
                .is_ok_and(|sig| verify_email_signature(&normalize_email(&v2.owner_email), &sig));
            if verified {
                for id in &unique_products {
                    map.insert(
                        id.clone(),
                        EntitlementInfo {
                            tier: EntitlementTier::Owned,
                            expires_at: None,
                            days_remaining: None,
                        },
                    );
                }
            }
            let owned = if verified { unique_products.len() } else { 0 };
            let locked = if verified { 0 } else { unique_products.len() };
            return (
                LicenseSummary {
                    license_present: true,
                    signature_valid: verified,
                    machine_match: verified,
                    error: if verified {
                        None
                    } else {
                        Some("Email license signature verification failed".to_string())
                    },
                    license_id: Some("LIFETIME".to_string()),
                    owner_email: Some(v2.owner_email),
                    issued_at: Some(v2.issued_at),
                    license_path: lic_path_str,
                    owned_count: owned,
                    trial_count: 0,
                    expired_count: 0,
                    locked_count: locked,
                },
                map,
            );
        }
    }

    // Schema v1: machine-bound per-plugin license
    let parsed: SignedLicenseFile = match serde_json::from_str(&raw) {
        Ok(p) => p,
        Err(e) => {
            return (
                LicenseSummary {
                    license_present: true,
                    signature_valid: false,
                    machine_match: false,
                    error: Some(format!("Invalid license file: {e}")),
                    license_id: None,
                    owner_email: None,
                    issued_at: None,
                    license_path: lic_path_str,
                    owned_count: 0,
                    trial_count: 0,
                    expired_count: 0,
                    locked_count: unique_products.len(),
                },
                map,
            );
        }
    };

    let (sig_ok, machine_ok, err) = verify_signed_file(&parsed, &verifying_key, machine_id);

    if sig_ok && machine_ok {
        let now = Utc::now();
        for rec in &parsed.payload.entitlements {
            let info = match rec.tier.as_str() {
                "owned" => EntitlementInfo {
                    tier: EntitlementTier::Owned,
                    expires_at: None,
                    days_remaining: None,
                },
                "trial" => {
                    if let Some(exp_str) = &rec.expires_at {
                        if let Ok(exp) = DateTime::parse_from_rfc3339(exp_str) {
                            let exp_utc = exp.with_timezone(&Utc);
                            let secs = (exp_utc - now).num_seconds();
                            if secs <= 0 {
                                EntitlementInfo {
                                    tier: EntitlementTier::Expired,
                                    expires_at: Some(exp_str.clone()),
                                    days_remaining: Some(0),
                                }
                            } else {
                                let days = (secs + 86399) / 86400;
                                EntitlementInfo {
                                    tier: EntitlementTier::Trial,
                                    expires_at: Some(exp_str.clone()),
                                    days_remaining: Some(days),
                                }
                            }
                        } else {
                            EntitlementInfo {
                                tier: EntitlementTier::Expired,
                                expires_at: rec.expires_at.clone(),
                                days_remaining: Some(0),
                            }
                        }
                    } else {
                        EntitlementInfo {
                            tier: EntitlementTier::Trial,
                            expires_at: None,
                            days_remaining: Some(14),
                        }
                    }
                }
                _ => EntitlementInfo {
                    tier: EntitlementTier::Locked,
                    expires_at: None,
                    days_remaining: None,
                },
            };
            map.insert(rec.product_id.clone(), info);
        }
    }

    let mut owned = 0;
    let mut trial = 0;
    let mut expired = 0;
    let mut locked = 0;
    for id in &unique_products {
        match map.get(id).map(|i| i.tier).unwrap_or(EntitlementTier::Locked) {
            EntitlementTier::Owned => owned += 1,
            EntitlementTier::Trial => trial += 1,
            EntitlementTier::Expired => expired += 1,
            EntitlementTier::Locked => locked += 1,
        }
    }

    (
        LicenseSummary {
            license_present: true,
            signature_valid: sig_ok,
            machine_match: machine_ok,
            error: err,
            license_id: Some(parsed.payload.license_id),
            owner_email: Some(parsed.payload.owner_email),
            issued_at: Some(parsed.payload.issued_at),
            license_path: lic_path_str,
            owned_count: owned,
            trial_count: trial,
            expired_count: expired,
            locked_count: locked,
        },
        map,
    )
}

fn write_signed_license(
    entitlements: Vec<LicenseEntitlementRecord>,
    owner_email: &str,
    machine_id: &str,
) -> Result<(), String> {
    let signing_key = load_or_create_dev_signing_key()?;
    let now = Utc::now();
    let payload = LicensePayload {
        license_id: format!(
            "lic_{}",
            hex::encode(&now.timestamp_nanos_opt().unwrap_or(0).to_be_bytes())[..12]
                .to_ascii_uppercase()
        ),
        owner_email: owner_email.to_string(),
        machine_id: machine_id.to_string(),
        issued_at: now.to_rfc3339(),
        entitlements,
    };
    let signed = sign_payload(&payload, &signing_key)?;
    let path = paths::license_file_path();
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent)
            .map_err(|e| format!("Failed to create App Support dir: {e}"))?;
    }
    let json = serde_json::to_string_pretty(&signed)
        .map_err(|e| format!("Failed to format license JSON: {e}"))?;
    fs::write(&path, json).map_err(|e| format!("Failed to write {}: {e}", path.display()))?;
    Ok(())
}

pub fn dev_set_entitlements(
    catalog: &Catalog,
    entitlements: &[DevEntitlement],
    owner_email: Option<String>,
) -> Result<LicenseSummary, String> {
    let machine_id = compute_machine_id();
    let now = Utc::now();
    let mut records = Vec::new();
    for item in entitlements {
        match item.tier {
            EntitlementTier::Owned => records.push(LicenseEntitlementRecord {
                product_id: item.product_id.clone(),
                tier: "owned".to_string(),
                expires_at: None,
            }),
            EntitlementTier::Trial => {
                let days = item.trial_days.unwrap_or(14).max(1);
                records.push(LicenseEntitlementRecord {
                    product_id: item.product_id.clone(),
                    tier: "trial".to_string(),
                    expires_at: Some((now + Duration::days(days)).to_rfc3339()),
                });
            }
            EntitlementTier::Expired => {
                records.push(LicenseEntitlementRecord {
                    product_id: item.product_id.clone(),
                    tier: "trial".to_string(),
                    expires_at: Some((now - Duration::days(1)).to_rfc3339()),
                });
            }
            EntitlementTier::Locked => {}
        }
    }

    let email = owner_email
        .filter(|s| !s.trim().is_empty())
        .unwrap_or_else(|| ISSUER_EMAIL.to_string());
    write_signed_license(records, &email, &machine_id)?;
    let (summary, _) = evaluate_license(catalog, &machine_id);
    Ok(summary)
}

pub fn start_trial(catalog: &Catalog, product_id: &str) -> Result<LicenseSummary, String> {
    if !paths::dev_key_path().exists() {
        return Err("Request a lifetime license code with your email to unlock.".to_string());
    }
    let machine_id = compute_machine_id();
    let (existing_summary, existing_map) = evaluate_license(catalog, &machine_id);
    let now = Utc::now();

    let mut records: Vec<LicenseEntitlementRecord> = Vec::new();
    for (pid, info) in existing_map {
        if pid == product_id {
            continue;
        }
        match info.tier {
            EntitlementTier::Owned => records.push(LicenseEntitlementRecord {
                product_id: pid,
                tier: "owned".to_string(),
                expires_at: None,
            }),
            EntitlementTier::Trial | EntitlementTier::Expired => {
                records.push(LicenseEntitlementRecord {
                    product_id: pid,
                    tier: "trial".to_string(),
                    expires_at: info.expires_at,
                })
            }
            EntitlementTier::Locked => {}
        }
    }

    records.push(LicenseEntitlementRecord {
        product_id: product_id.to_string(),
        tier: "trial".to_string(),
        expires_at: Some((now + Duration::days(14)).to_rfc3339()),
    });

    let email = existing_summary
        .owner_email
        .unwrap_or_else(|| ISSUER_EMAIL.to_string());
    write_signed_license(records, &email, &machine_id)?;
    let (summary, _) = evaluate_license(catalog, &machine_id);
    Ok(summary)
}

pub fn activate_license_key(
    catalog: &Catalog,
    email: Option<&str>,
    raw_key: &str,
) -> Result<LicenseSummary, String> {
    let trimmed = raw_key.trim();
    let upper = trimmed.to_ascii_uppercase();
    if upper.starts_with("CUAP-") || upper.starts_with("CUA2-") {
        let em = email
            .map(|s| s.trim())
            .filter(|s| !s.is_empty())
            .ok_or_else(|| "Enter your email address along with your license code.".to_string())?;
        return activate_email_lifetime_code(catalog, em, trimmed);
    }
    Err("Enter your email and the CUAP-... license code sent to you.".to_string())
}

pub fn dev_generate_serial(scope: &str) -> Result<String, String> {
    let clean_scope = scope.trim().to_ascii_uppercase();
    let mut bytes = [0u8; 4];
    use rand::RngCore;
    OsRng.fill_bytes(&mut bytes);
    let h = hex::encode_upper(bytes);
    Ok(format!("CUA-{clean_scope}-{}-{}", &h[0..4], &h[4..8]))
}

pub fn deactivate_machine() -> Result<(), String> {
    let path = paths::license_file_path();
    if path.exists() {
        fs::remove_file(&path)
            .map_err(|e| format!("Failed to remove {}: {e}", path.display()))?;
    }
    Ok(())
}

/// Open the default mail client with a pre-filled license request to Dame.
pub fn request_friend_license_email(friend_email: &str) -> Result<String, String> {
    let norm = normalize_email(friend_email);
    if !norm.contains('@') || !norm.contains('.') {
        return Err("Enter a valid email address.".to_string());
    }
    let subject = "Chained%20Up%20Audio%20Lifetime%20License%20Request";
    let body = format!(
        "Hey%20Dame%2C%0A%0APlease%20send%20my%20Chained%20Up%20Audio%20lifetime%20license%20code%20for%20this%20email%3A%0A%0AEmail%3A%20{}%0A",
        norm.replace('@', "%40")
    );
    let mailto = format!("mailto:{ISSUER_EMAIL}?subject={subject}&body={body}");
    let _ = Command::new("/usr/bin/open").arg(&mailto).status();
    Ok(format!("License request opened for {norm} → {ISSUER_EMAIL}"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn issued_licenses_are_appended_to_the_ledger() {
        let dir = std::env::temp_dir().join(format!("cua-ledger-test-{}", std::process::id()));
        let ledger = dir.join("issued-licenses.jsonl");
        let _ = fs::remove_dir_all(&dir);
        record_issued_license(&ledger, "a@b.co", "CUA2-one").unwrap();
        record_issued_license(&ledger, "c@d.co", "CUA2-two").unwrap();
        let lines: Vec<serde_json::Value> = fs::read_to_string(&ledger)
            .unwrap()
            .lines()
            .map(|l| serde_json::from_str(l).unwrap())
            .collect();
        assert_eq!(lines.len(), 2);
        assert_eq!(lines[0]["email"], "a@b.co");
        assert_eq!(lines[1]["code"], "CUA2-two");
        let _ = fs::remove_dir_all(&dir);
    }

    /// Live check against the deployed server: `cargo test -- --ignored activation_server` (Dame's Mac only).
    #[test]
    #[ignore]
    fn activation_server_round_trip() {
        let token = fs::read_to_string(paths::admin_token_path()).unwrap();
        let reply = activation_post("/mint", serde_json::json!({ "email": "roundtrip@test.invalid" }), Some(token.trim())).unwrap();
        let code = reply["code"].as_str().unwrap();
        assert_eq!(code.len(), 20);
        assert!(code.starts_with("CUAP-"));
        let sig = verify_email_lifetime_code(" RoundTrip@test.invalid ", &code.to_ascii_lowercase()).unwrap();
        assert!(verify_email_signature("roundtrip@test.invalid", &sig));
        assert!(verify_email_lifetime_code("other@test.invalid", code).is_err());
        assert!(activation_post("/mint", serde_json::json!({ "email": "x@test.invalid" }), Some("wrong")).is_err());
    }

    #[test]
    fn ed25519_email_lifetime_verify_and_mismatch() {
        let key = SigningKey::generate(&mut OsRng);
        let vk = key.verifying_key();
        let email = "friend@studio.com";
        let msg = email_lifetime_message(email, "all");
        let sig = key.sign(msg.as_bytes());
        assert!(vk.verify(msg.as_bytes(), &sig).is_ok());

        let wrong_msg = email_lifetime_message("other@studio.com", "all");
        assert!(vk.verify(wrong_msg.as_bytes(), &sig).is_err());
    }
}
