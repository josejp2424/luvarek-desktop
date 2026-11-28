# Luvarek Polkit

Native Qt6 authentication agent using the official libpolkit-agent API. The original
EssoraPolkit 0.1.0-uifix source excerpts, copyright and license are preserved under
`legacy-credits/` as reference material; the GTK code is not compiled. The new C++
implementation uses a registered PolkitAgentListener and PolkitAgentSession for
challenge/response. No policy changes, privileged helper, or password storage.

Run as the logged-in unprivileged user, with a working system D-Bus/polkitd and
elogind/PAM session where available. Never run an agent using sudo. Registration
failure is reported on stderr and does not terminate the desktop. Competing agents
are not killed; polkit's registration is authoritative. Concurrent requests are
rejected rather than overlapped. UI currently has English and Spanish labels; PAM
prompts are supplied by the backend. Real authentication, cancellation and retry
must be tested on a disposable non-root Essora session before production use.
