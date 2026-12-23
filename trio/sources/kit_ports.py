# BUILD34 : le kit, dans l'ordre de perc_kit.h. (libelle, cle des symboles, famille)
# Les cles des sons deja presents sont gardees : les reglages et les pads MIDI
# deja assignes de ces sons suivent.
KIT = [
    ("KICK",    "kick",       "GRAVE"),
    ("KICK AC", "kick_ac",    "GRAVE"),
    ("STOMP",   "stomp",      "GRAVE"),
    ("SNARE",   "snare",      "PEAU"),
    ("RIM",     "rim",        "BOIS"),
    ("SIDESTK", "sidestick",  "BOIS"),
    ("SLAP",    "cajon_slap", "BOIS"),
    ("TAMBOUR", "tambour",    "SECOUE"),
    ("TAMB 2",  "tambour2",   "SECOUE"),
    ("MARACA",  "maraca",     "SECOUE"),
    ("HAT",     "hat",        "METAL"),
    ("HATLOFI", "hat_lofi",   "METAL"),
    ("COWBELL", "cowbell",    "METAL"),
    ("CRASH",   "crash",      "METAL"),
    ("CLAP",    "clap",       "MAINS"),
    ("DOIGTS",  "doigts",     "MAINS"),
]
BLOCK = ("pad", "vol", "pitch", "decay", "tone", "mute")
