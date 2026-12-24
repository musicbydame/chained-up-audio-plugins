#!/usr/bin/env python3
"""
Chained Up Audio: answer friends' lifetime-licence requests automatically.

The Hub's "Request Code" opens a mail to musicbydame.us@gmail.com with the subject below and
"Email: <their email>" in the body. This finds those requests, mints an email-bound CUAP code
with this Mac's private key (issue_friend_key), and saves a reply in the same thread as a Gmail
DRAFT. It never sends: you review each draft and press Send. Each request is drafted once;
handled message ids are kept in STATE_FILE (the stored Gmail login is read + compose only, so it
can't label messages). A hand-written request without the "Email:" line gets a code for the
address it came from.

Run (uses the workspace-mcp Gmail login stored on this Mac):
  uvx --from workspace-mcp python3 tools/license_mailer.py [--dry-run]
"""

import argparse
import base64
import html as html_lib
import json
import os
import re
import subprocess
import sys
from email.message import EmailMessage
from email.utils import parseaddr

SENDER = "musicbydame.us@gmail.com"
# any word order, inbox or spam (nothing is sent without review, so spam is safe to draft for)
QUERY = "subject:(chained up audio license request) in:anywhere -in:trash -in:sent -in:drafts newer_than:30d"
QUERY_ALT = "subject:(chained up audio licence request) in:anywhere -in:trash -in:sent -in:drafts newer_than:30d"
MAX_PER_RUN = 10  # caps drafts per run, so a flood of requests can't bury the inbox
STATE_FILE = os.path.expanduser("~/.local/state/chained-up-license-mailer/answered.json")
ISSUER = [
    os.path.expanduser("~/.config/chained-up-hub-dev/issue_friend_key"),  # beside the keys: survives a cleaned target/
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "../hub/src-tauri/target/release/issue_friend_key"),
]
EMAIL_RE = re.compile(r"^[^@\s<>]+@[^@\s<>]+\.[A-Za-z]{2,}$")


def requested_email(body):
    """The address the friend typed into the Hub ("Email: x@y.z" line), or None."""
    m = re.search(r"Email:\s*(\S+)", body)
    if not m:
        return None
    email = m.group(1).strip().strip(".,;").lower()
    return email if EMAIL_RE.match(email) else None


def mint_code(email):
    exe = next((p for p in ISSUER if os.access(p, os.X_OK)), None)
    if exe is None:
        raise RuntimeError("issue_friend_key not found (see 'Automatic reply drafts' in hub/README.md)")
    out = subprocess.run([exe, email], capture_output=True, text=True, check=True).stdout
    m = re.search(r"^Lifetime Code: (CUAP-\S+|CUA2-\S+)$", out, re.M)
    if not m:
        raise RuntimeError(f"issue_friend_key gave no code for {email}")
    return m.group(1)


def body_text(payload, mime="text/plain"):
    """First part of the given type in a Gmail message payload, decoded."""
    if payload.get("mimeType") == mime and payload.get("body", {}).get("data"):
        return base64.urlsafe_b64decode(payload["body"]["data"]).decode("utf-8", "replace")
    for part in payload.get("parts", []) or []:
        text = body_text(part, mime)
        if text:
            return text
    return ""


def plain_body(payload):
    """The message as plain text; HTML-only mails (some clients) have their tags stripped."""
    text = body_text(payload)
    if text:
        return text
    html = body_text(payload, "text/html")
    return html_lib.unescape(re.sub(r"<br\s*/?>|</p>|</div>", "\n", re.sub(r"<(?!br|/p|/div)[^>]+>", "", html), flags=re.I))


def reply_text(email, code):
    return (
        "Hey,\n\n"
        f"Here's your Chained Up Audio lifetime license code (it only works with {email}):\n\n"
        f"{code}\n\n"
        "To activate:\n"
        "1. Open Chained Up Audio Hub.\n"
        "2. Click Download on any plug-in (or Activate Key at the top).\n"
        f"3. On the Activate tab, enter {email} and paste the code above.\n"
        "4. Click Download on each plug-in you want, then rescan plug-ins in Ableton / FL Studio, "
        "or restart Logic.\n\n"
        "Dame\n"
    )


def load_state():
    try:
        with open(STATE_FILE) as f:
            return set(json.load(f))
    except FileNotFoundError:
        return set()


def save_state(ids):
    os.makedirs(os.path.dirname(STATE_FILE), exist_ok=True)
    tmp = STATE_FILE + ".tmp"
    with open(tmp, "w") as f:
        json.dump(sorted(ids), f)
    os.replace(tmp, STATE_FILE)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--dry-run", action="store_true", help="show what would be drafted; create and record nothing")
    args = ap.parse_args()

    from googleapiclient.discovery import build
    from auth.credential_store import get_credential_store

    creds = get_credential_store().get_credential(SENDER)
    if not creds:
        sys.exit(f"No stored Gmail login for {SENDER}")
    gmail = build("gmail", "v1", credentials=creds)

    answered = load_state()
    found, seen = [], set()
    for q in (QUERY, QUERY_ALT):
        for ref in gmail.users().messages().list(userId="me", q=q, maxResults=50).execute().get("messages", []):
            if ref["id"] not in seen:
                seen.add(ref["id"])
                found.append(ref)
    drafted = 0
    for ref in found:
        if ref["id"] in answered:
            continue
        if drafted >= MAX_PER_RUN:
            print(f"Stopping at {MAX_PER_RUN} drafts this run; the rest come next run.")
            break
        msg = gmail.users().messages().get(userId="me", id=ref["id"], format="full").execute()
        headers = {h["name"].lower(): h["value"] for h in msg["payload"].get("headers", [])}
        reply_to = parseaddr(headers.get("reply-to") or headers.get("from", ""))[1].lower()
        if reply_to == SENDER or not EMAIL_RE.match(reply_to or ""):
            print(f"Skipping {ref['id']}: no usable sender address")
            answered.add(ref["id"])  # don't re-check a malformed request every run
            continue
        # the email they typed into the Hub; a hand-written request uses the address it came from
        email = requested_email(plain_body(msg["payload"])) or reply_to

        if args.dry_run:  # before minting: minting appends to the issued-licence ledger
            print(f"[dry run] would draft a code for {email} to {reply_to}")
            continue
        code = mint_code(email)

        reply = EmailMessage()
        reply["To"] = reply_to
        reply["From"] = f"Dame <{SENDER}>"
        subject = headers.get("subject", "Chained Up Audio Lifetime License Request")
        reply["Subject"] = subject if subject.lower().startswith("re:") else "Re: " + subject
        if headers.get("message-id"):
            reply["In-Reply-To"] = headers["message-id"]
            reply["References"] = headers["message-id"]
        reply.set_content(reply_text(email, code))
        raw = base64.urlsafe_b64encode(reply.as_bytes()).decode("ascii")
        # drafts ONLY, never messages().send(): you review and press Send
        gmail.users().drafts().create(userId="me", body={"message": {"raw": raw, "threadId": msg["threadId"]}}).execute()
        answered.add(ref["id"])
        save_state(answered)  # after each draft, so a crash mid-run never drafts twice
        drafted += 1
        print(f"Drafted code for {email} to {reply_to}")

    if not args.dry_run:
        save_state(answered)
    print(f"Done: {drafted} drafted.")


if __name__ == "__main__":
    main()
