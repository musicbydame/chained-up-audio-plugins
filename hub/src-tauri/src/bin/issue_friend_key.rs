fn main() {
    let arg = std::env::args().nth(1);
    match arg.as_deref() {
        Some("--pubkey") => match chained_up_audio_hub_lib::dev_public_key_hex() {
            Ok(hex) => println!("{hex}"),
            Err(e) => {
                eprintln!("Error: {e}");
                std::process::exit(1);
            }
        },
        Some(email) if !email.starts_with('-') => {
            match chained_up_audio_hub_lib::issue_friend_license_code(email) {
                Ok(code) => {
                    println!("Email: {}", email.trim().to_ascii_lowercase());
                    println!("Lifetime Code: {code}");
                    println!();
                    println!("--- Reply template ---");
                    println!("Here is your Chained Up Audio lifetime license code (bound to {}):", email.trim().to_ascii_lowercase());
                    println!();
                    println!("{code}");
                    println!();
                    println!("Open Chained Up Audio Hub -> Activate Key -> enter your email + this code.");
                }
                Err(e) => {
                    eprintln!("Error: {e}");
                    std::process::exit(1);
                }
            }
        }
        _ => {
            eprintln!("Usage:");
            eprintln!("  issue_friend_key <friend@email.com>   Mint an email-bound lifetime code");
            eprintln!("  issue_friend_key --pubkey             Print the 32-byte Ed25519 public key hex");
            std::process::exit(1);
        }
    }
}
