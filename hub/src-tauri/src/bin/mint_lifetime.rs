fn main() {
    let email = std::env::args()
        .nth(1)
        .unwrap_or_else(|| "emad9ahang@gmail.com".to_string());
    match chained_up_audio_hub_lib::mint_owner_lifetime_license(&email) {
        Ok(summary) => {
            println!(
                "Minted lifetime license {} for {} ({} owned, signature_valid={}, machine_match={})",
                summary.license_id.as_deref().unwrap_or("?"),
                summary.owner_email.as_deref().unwrap_or("?"),
                summary.owned_count,
                summary.signature_valid,
                summary.machine_match
            );
            println!("Path: {}", summary.license_path);
        }
        Err(e) => {
            eprintln!("Error: {e}");
            std::process::exit(1);
        }
    }
}
