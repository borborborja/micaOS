"""Local actions. Only call parse() on an explicit first-person turn, never a model's response.

tools/export_intents.py mirrors these bounded rules in Pocket for offline use.
Uppercase actions are writes and always require approval. Lowercase ones are
read-only and never enter a model's conversation context.
"""
import re

# Keep patterns portable between Python re, ICU and java.util.regex.
REMIND = r"(?:recorda[' -]m|avisa[' -]m|recuérdame|avísame|remind me|ricordami)"
DELAY = r"(?:d'aquí (?:a|uns)|d'aqui (?:a|uns)|en|dentro de|in|tra|fra) ([^,]{1,23}?) (minuts?|minutos?|minutes?|minut[io]|min|hora|hores|horas|hours?|ora|ore)"
JOIN = r"[, ]+(?:(?:que|to|di) )?"
RULES = (
    ("s", r"(?:què (?:hi ha|tinc) a la llista(?: de la compra)?|llegeix(?:-me)? la llista de la compra|qué (?:hay|tengo) en la lista de la compra|lee (?:mi|la) lista de la compra|(?:read|show)(?: me)? (?:the|my) shopping list|what(?:'s| is) on my shopping list|leggi la lista della spesa|cosa c'è nella lista della spesa)"),
    ("r", r"(?:quins recordatoris tinc|llegeix(?:-me)? els recordatoris|qué recordatorios tengo|lee mis recordatorios|(?:read|show)(?: me)? my reminders|leggi i (?:miei )?promemoria)"),
    ("a", r"(?:què tinc avui|què tinc a l'agenda(?: d'avui)?|llegeix(?:-me)? l'agenda d'avui|qué tengo hoy|lee (?:la|mi) agenda de hoy|what(?:'s| is) on my (?:calendar|agenda)(?: today)?|what do i have today|read my calendar|cosa ho oggi|leggi l'agenda di oggi)"),
    ("T", r"(?:(?:posa|inicia|engega|pon|inicia|set|start|avvia|imposta) )?(?:(?:un|el|a|the|il) )?(?:temporitzador|temporizador|timer)(?: (?:de|per|para|for|da|di|d'))?[,]? (.+?) (?:minuts?|minutos?|minutes?|minut[io]|min)"),
    ("T", r"(?:set |start )?(?:a )?([a-z0-9]+)[ -]minute timer"),
    ("S", r"(?:afegeix|apunta|anota) (.+?) a la (?:meva )?llista (?:de (?:la )?compra|del súper)"),
    ("S", r"(?:añade|apunta|agrega|anota) (.+?) a (?:la|mi) lista de (?:la )?compra"),
    ("S", r"(?:add|put) (.+?) (?:to|on) (?:my|the) shopping list"),
    ("S", r"aggiungi (.+?) alla (?:mia )?lista della spesa"),
    ("S", r"(?:(?:afegeix|apunta|anota) a la llista de (?:la )?compra|(?:añade|apunta|anota) a la lista de (?:la )?compra|aggiungi alla lista della spesa|llista de la compra|lista de la compra|shopping list|lista della spesa)[,:]? (.+)"),
    ("M", r"(?:recorda que|recorda això|desa a la memòria|recuerda que|guarda en la memoria|remember that|save to memory|ricorda che|salva in memoria)[,:]? (.+)"),
    # '@' is the same command with the delay after the message.
    ("B", REMIND + r"[, ]+" + DELAY + JOIN + r"(.+)"),
    ("@", REMIND + JOIN + r"(.+?)[, ]+" + DELAY),
    ("R", r"(?:recorda[' -]m|recorda'm que|crea un recordatori(?: per)?|recuérdame|crea un recordatorio(?: para)?|remind me(?: to)?|add a reminder(?: to)?|ricordami(?: di)?|crea un promemoria)[,:]? (.+)"),
    ("D", r"(?:apunta al diari|anota al diari|escriu al diari|diari|apunta en el diario|anota en el diario|diario|add to my diary|diary entry|write in my diary|scrivi nel diario)[,:]? (.+)"),
    ("E", r"(?:crea una cita(?: per)?|afegeix (?:una cita|un acte)(?: per)?|añade una cita(?: para)?|create an? (?:event|appointment)(?: for)?|add an event(?: for)?|crea un (?:appuntamento|evento)(?: per)?)[,:]? (.+)"),
)
NUMBERS = {
    1: "un u uno una one an a", 2: "dos dues two due", 3: "tres three tre", 4: "quatre cuatro four quattro",
    5: "cinc cinco five cinque", 6: "sis seis six sei", 7: "set siete seven sette", 8: "vuit ocho eight otto",
    9: "nou nueve nine nove", 10: "deu diez ten dieci", 11: "onze once eleven undici",
    12: "dotze doce twelve dodici", 13: "tretze trece thirteen tredici", 14: "catorze catorce fourteen quattordici",
    15: "quinze quince fifteen quindici", 16: "setze dieciséis sixteen sedici",
    17: "disset diecisiete seventeen diciassette", 18: "divuit dieciocho eighteen diciotto",
    19: "dinou diecinueve nineteen diciannove", 20: "vint veinte twenty venti", 25: "vint-i-cinc veinticinco venticinque",
    30: "trenta treinta thirty", 40: "quaranta cuarenta forty", 45: "quaranta-cinc quarantacinque",
    60: "seixanta sesenta sixty sessanta", 90: "noranta noventa ninety novanta",
}
WORDS = {word: val for val, forms in NUMBERS.items() for word in forms.split()}
WORDS.update({"twenty five": 25, "twenty-five": 25, "forty five": 45, "forty-five": 45,
              "cuarenta y cinco": 45, "quaranta cinc": 45, "vint i cinc": 25})


def parse(question):
    if len(question.encode()) > 8192:
        return None
    text = " ".join(question.split()).strip("¡¿!.? ").replace("’", "'")
    text = re.sub(r"^(?:mica|hey mica|ei mica|oye mica|ehi mica)[,]? ", "", text, flags=re.I)
    for code, pattern in RULES:
        match = re.fullmatch(pattern, text, flags=re.I)
        if match:
            value = match.group(1).strip() if match.groups() else ""
            if code in ("B","@"):
                label, number, unit = match.groups() if code == "@" else (match[3], match[1], match[2])
                count = int(number) if re.fullmatch("[0-9]{1,4}", number) else WORDS.get(number.lower(), 0)
                count *= 1 if unit.lower().startswith("m") else 60
                if not 1 <= count <= 1440:
                    return "b", ""
                code, value = "B", f"{count} {label.strip()}"
            if code == "T":
                number = int(value) if re.fullmatch("[0-9]{1,3}", value) else WORDS.get(value.lower(), 0)
                if not 1 <= number <= 180:
                    return "x", ""
                value = str(number)
            if code.isupper() and (not value or len(value.encode()) > 78):
                return "l", ""
            return code, value
    return None


# Text sent back to the device in the language of the current turn.
PHRASES = {
    "B": ("Reminder set on your watch.", "Aviso programado en el reloj.", "Avís programat al rellotge.", "Promemoria impostato sull’orologio."),
    "b": ("Choose between one minute and 24 hours.", "Elige entre un minuto y 24 horas.", "Tria entre un minut i 24 hores.", "Scegli da un minuto a 24 ore."),
    "u": ("Ask for this alert on the watch.", "Pide el aviso desde el reloj.", "Demana l’avís des del rellotge.", "Chiedi l’avviso dall’orologio."),
    "f": ("Check the clock and reminder space.", "Revisa la hora y el espacio para avisos.", "Revisa l’hora i l’espai per a avisos.", "Controlla ora e spazio per gli avvisi."),
    "T": ("Timer started.", "Temporizador iniciado.", "Temporitzador en marxa.", "Timer avviato."),
    "D": ("Saved to your diary.", "Guardado en tu diario.", "Desat al diari.", "Salvato nel diario."),
    "S": ("Added to the shopping list.", "Añadido a la lista de la compra.", "Ja és a la llista de la compra.", "Aggiunto alla lista della spesa."),
    "R": ("Saved to reminders, without an alarm.", "Guardado en recordatorios, sin alarma.", "Desat a recordatoris, sense alarma.", "Salvato nei promemoria, senza sveglia."),
    "M": ("Saved in local memory.", "Guardado en la memoria local.", "Desat a la memòria local.", "Salvato nella memoria locale."),
    "E": ("Review the time and confirm on your device.", "Revisa la hora y confirma en tu dispositivo.", "Revisa l’hora i confirma al dispositiu.", "Verifica l’ora e conferma sul dispositivo."),
    "x": ("Choose 1 to 180 minutes.", "Elige entre 1 y 180 minutos.", "Tria entre 1 i 180 minuts.", "Scegli da 1 a 180 minuti."),
    "l": ("Use a shorter entry.", "Haz una entrada más corta.", "Fes una entrada més curta.", "Usa un testo più breve."),
    "n": ("The list is empty.", "La lista está vacía.", "La llista és buida.", "La lista è vuota."),
    "a": ("Sync today's calendar first.", "Sincroniza primero la agenda.", "Sincronitza primer l’agenda d’avui.", "Sincronizza prima l’agenda."),
    "-": ("Cancelled.", "Cancelado.", "Cancel·lat.", "Annullato."),
    "!": ("Could not save. Check the app.", "No se ha podido guardar. Revisa la app.", "No s’ha pogut desar. Revisa l’aplicació.", "Salvataggio non riuscito. Controlla l’app."),
    "w": ("Start the timer from the watch.", "Inicia el temporizador desde el reloj.", "Inicia el temporitzador des del rellotge.", "Avvia il timer dall’orologio."),
}


def phrase(code, lang):
    return PHRASES[code][("en", "es", "ca", "it").index(lang)]
