"""Local actions. Only call parse() on an explicit first-person turn, never a model's response.

tools/export_intents.py mirrors these bounded rules in Pocket for offline use.
Uppercase actions are writes and always require approval. Lowercase ones are
read-only and never enter a model's conversation context.
"""
import re

# Keep patterns portable between Python re, ICU and java.util.regex.
REMIND = r"(?:recorda[' -]me?|avisa[' -]me?|recuérdame|avísame|remind me|ricordami)"
DELAY = r"(?:d'aquí (?:a|uns)|d'aqui (?:a|uns)|en|dentro de|in|tra|fra) ([^,]{1,23}?) (minuts?|minutos?|minutes?|minut[io]|min|hora|hores|horas|hours?|ora|ore)"
JOIN = r"[, ]+(?:(?:que|to|di) )?"
# Common words do not count as evidence for a note search.
IGNORED = ("el la els les al als en per pels pel una un uns unes de del dels que a em hi ha ho he es "
           "com qui va vam van vaig has havia sobre dir el meu meva meves amb quan on ser esta era "
           "su los las una unos unas por con para fue dijo se hemos habia han donde cuando mis mi "
           "the a an or and in on it at to of how where who when what why did my we i for from "
           "about is said say have had was were will do does can this that "
           "il lo gli le un una uno per della dei del che con da cosa come nei di mio mia abbiamo alle "
           "delle detto nel cui sull sul").split()
ALARM = (r"(?:desperta[' -]me?|(?:posa |activa )?(?:(?:una |l')?alarma|(?:un |el )?despertador)|"
         r"despiértame|(?:pon |activa )?(?:(?:una |la )?alarma|(?:un |el )?despertador)|"
         r"wake me(?: up)?|(?:set )?(?:an? )?alarm|svegliami|(?:imposta )?(?:una |la )?sveglia)")
DAILY = r"(?:cada dia|cada día|tots els dies|todos los días|every day|daily|ogni giorno|tutti i giorni)"
AT = r"(?:(?:a les|a las|a la|at|for|alle|a) |all' ?|a l' ?)"
HOURS = {"midnight":0,"mitjanit":0,"medianoche":0,"mezzanotte":0,"noon":12,"migdia":12,
         "mediodía":12,"mezzogiorno":12}
TIME = r"([a-zà-ÿ0-9]+)(?:[:.h]([0-9]{2})| (i quart|i mitja|i tres quarts|y cuarto|y media|e un quarto|e mezza|thirty))?(?: *(am|pm|a\.m|p\.m|del matí|de la tarda|del vespre|de la nit|de la mañana|de la tarde|de la noche|di mattina|di sera|h))?"
QUARTS = r"(un quart|dos quarts|tres quarts) (?:de |d')([a-zà-ÿ0-9]+)"
PM = ("pm","p.m","de la tarda","del vespre","de la nit","de la tarde","de la noche","di sera")
OFFSET = {"i quart":15,"i mitja":30,"i tres quarts":45,"y cuarto":15,"y media":30,
          "e un quarto":15,"e mezza":30,"thirty":30,"un quart":15,"dos quarts":30,"tres quarts":45}

FACTS = "hdpcy"
RULES = (
    ("h", r"(?:quina hora és|quina hora es|em dius l'hora|digues-me l'hora|qué hora es|dime la hora|what time is it(?: now)?|what(?:'s| is) the time|tell me the time|che (?:ora è|ore sono))"),
    ("d", r"(?:quin dia (?:és|som)(?: avui)?|a quin dia som|quina data és avui|qué día es(?: hoy)?|a qué fecha estamos|what day is it(?: today)?|what(?:'s| is) (?:today's|the) date(?: today)?|che giorno è(?: oggi)?)"),
    ("p", r"(?:quanta bateria (?:em |et )?queda(?: al rellotge)?|quina bateria (?:em |et )?queda|com (?:està|va) la bateria(?: del rellotge)?|nivell de bateria|cuánta batería (?:me |te )?queda(?: en el reloj)?|nivel de batería|how much battery (?:is left|do (?:i|you) have(?: left)?)|(?:what(?:'s| is) (?:the |my |your )?)?battery (?:level|percentage)|quanta batteria (?:mi |ti )?(?:resta|rimane)|livello (?:di |della )?batteria)"),
    ("c", r"(?:a quina hora (?:tinc|està) (?:el despertador|l'alarma(?: diària)?)|tinc (?:el despertador activat|l'alarma(?: diària)? activada)|a qué hora (?:tengo|está) (?:el despertador|la alarma(?: diaria)?)|what time is my (?:daily )?alarm(?: set for)?|is my daily alarm (?:on|set)|a che ora (?:è |ho )?(?:impostata )?la sveglia)"),
    ("y", r"(?:quin temps fa(?: ara)?|quina temperatura (?:fa|tenim)(?: ara)?|com està el temps|qué tiempo hace(?: ahora)?|qué temperatura (?:hay|hace)(?: ahora)?|what(?:'s| is) the (?:weather(?: like)?|temperature)(?: (?:right )?now)?|che tempo fa(?: adesso)?|che temperatura c'è)"),
    ("A", ALARM + " " + DAILY + " " + AT + r"(.+)"),
    ("A", ALARM + " " + AT + r"(.+?) " + DAILY),
    ("A", r"(?:set (?:a )?daily alarm|(?:posa |pon )?(?:una |la |l')?alarma diària|(?:posa |pon )?(?:una |la )?alarma diaria|(?:imposta )?(?:una |la )?sveglia giornaliera) " + AT + r"(.+)"),
    ("C", r"(?:desactiva (?:l'alarma diària|el despertador diari|la alarma diaria|el despertador diario)|(?:disable|turn off|cancel) (?:the |my )?daily alarm|disattiva la sveglia giornaliera)"),
    ("K", ALARM + " " + AT + r"(.+)"),
    ("q", r"(?:(?:busca|cerca|troba|mira) (?:(?:a|en|entre) )?les (?:meves )?notes|(?:busca|encuentra|mira) en (?:las|mis) notas|(?:search|look in|check) (?:my |the )?notes|(?:cerca|trova) (?:nelle (?:mie )?note|nei (?:miei )?appunti))[,:]?(?: (?:sobre|for|about))?(?: (.+))?"),
    ("q", r"(?:busca|cerca|troba|encuentra|find|look for|search for|trova) (.+?) (?:a les (?:meves )?notes|en (?:las|mis) notas|in (?:my |the )?notes|nelle (?:mie )?note|nei (?:miei )?appunti)"),
    ("s", r"(?:què (?:hi ha|tinc) a la llista(?: de la compra)?|llegeix(?:-me)? la llista de la compra|qué (?:hay|tengo) en la lista de la compra|lee (?:mi|la) lista de la compra|(?:read|show)(?: me)? (?:the|my) shopping list|what(?:'s| is) on my shopping list|leggi la lista della spesa|cosa c'è nella lista della spesa)"),
    ("r", r"(?:quins recordatoris tinc|llegeix(?:-me)? els recordatoris|qué recordatorios tengo|lee mis recordatorios|(?:read|show)(?: me)? my reminders|leggi i (?:miei )?promemoria)"),
    ("j", r"(?:(?:quina|quan|on) (?:és|es) (?:la )?(?:meva )?(?:pr[òóo]xima|propera|següent) (?:cita|reunió)|(?:quan|a quina hora) (?:tinc|comença) la (?:pr[òóo]xima|propera|següent) (?:cita|reunió)|què (?:tinc|ve) després|(?:cuál|cuándo|dónde) es (?:mi|la) (?:próxima|siguiente) (?:cita|reunión)|(?:cuándo|a qué hora) tengo (?:mi|la) próxima (?:cita|reunión)|(?:what|when|where)(?:'s| is) (?:my |the )?next (?:appointment|event|meeting)|what(?:'s| is) next (?:on (?:my |the )?(?:calendar|agenda)|for me)|(?:qual è|quando è|quando ho|dov'è) (?:il |la )?(?:mio |mia )?(?:prossimo appuntamento|prossima riunione))"),
    ("o", r"(?:què tinc ara(?: (?:mateix|a l'agenda))?|quina (?:cita|reunió) tinc ara|qué tengo ahora(?: mismo)?|what do i have (?:right )?now|what(?:'s| is) on my calendar (?:right )?now|cosa ho (?:adesso|ora))"),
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
    ("B", REMIND + r"[,. ]+" + DELAY + JOIN + r"(.+)"),
    ("@", REMIND + JOIN + r"(.+?)[, ]+" + DELAY),
    ("R", r"(?:recorda[' -]m|recorda'm que|crea un recordatori(?: per)?|recuérdame|crea un recordatorio(?: para)?|remind me(?: to)?|add a reminder(?: to)?|ricordami(?: di)?|crea un promemoria)[,:]? (.+)"),
    ("D", r"(?:apunta al diari|anota al diari|escriu al diari|diari|apunta en el diario|anota en el diario|diario|add to my diary|diary entry|write in my diary|scrivi nel diario)[,:]? (.+)"),
    ("E", r"(?:(?:crea|afegeix|anota|apunta) (?:una cita|un acte|un esdeveniment)(?: per| para)?|(?:crea|añade|apunta) (?:una cita|un evento)(?: para)?|(?:create|add|schedule) an? (?:event|appointment)(?: for)?|(?:crea|aggiungi) un (?:appuntamento|evento)(?: per)?)[,:]? (.+)"),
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


def clock(raw):
    value=raw.lower()
    if value in HOURS:
        return f"{HOURS[value]:02d}:00"
    def number(token):
        return int(token) if re.fullmatch("[0-9]{1,2}", token) else WORDS.get(token,-1)
    quarters=re.fullmatch(QUARTS,value)
    if quarters:
        h=number(quarters[2])
        return f"{(h-1)%24:02d}:{OFFSET[quarters[1]]:02d}" if 1<=h<=24 else None
    match=re.fullmatch(TIME,value)
    if not match:
        return None
    h=number(match[1])
    minute=int(match[2]) if match[2] else OFFSET.get(match[3],0)
    if not (0<=h<24 and 0<=minute<60):
        return None
    period=match[4]
    if period and period!="h":
        if not 1<=h<=12:
            return None
        h=h%12+(12 if period in PM else 0)
    return f"{h:02d}:{minute:02d}"


# The phone and the bridge use their local civil time. A proposal always
# shows an absolute date. Missing, past or ambiguous times stay undated.
DAYS = {
    0: ("avui","hoy","today","oggi"),
    1: ("demà","dema","mañana","tomorrow","domani"),
    2: ("demà passat","dema passat","passat demà","pasado mañana","the day after tomorrow","day after tomorrow","dopodomani"),
    11: ("dilluns","lunes","monday","lunedì"),
    12: ("dimarts","martes","tuesday","martedì"),
    13: ("dimecres","miércoles","wednesday","mercoledì"),
    14: ("dijous","jueves","thursday","giovedì"),
    15: ("divendres","viernes","friday","venerdì"),
    16: ("dissabte","sábado","saturday","sabato"),
    17: ("diumenge","domingo","sunday","domenica"),
}
EVENT_DAY = {word:k for k,words in DAYS.items() for word in words}
_DAY = ("("+"|".join(sorted(EVENT_DAY,key=len,reverse=True))+r"|20[0-9]{2}-[0-9]{2}-[0-9]{2})")
_TIME = "(" + re.sub(r"\((?!\?)","(?:",QUARTS+"|"+TIME) + ")"
# An explicit connector prevents treating the unparsed part of an hour
# (e.g. "a les set i vint") as an event title.
EVENT = (r"(?:(.{1,70}?)(?:, | )(?:(?:per|para|for) )?)??(?:(?:el|on|il) )?"
         + _DAY + r",? " + AT + _TIME +
         r"(?:(?:[,.:] | (?:per a|per|para|for|called|titulat|titulada|titulado|intitolato) )(.+)| ((?:amb|con|with) .+))?")
EVENT_NAME = {"en":"Appointment","es":"Cita","ca":"Cita","it":"Appuntamento"}


def event_text(raw,lang,now=None):
    """Return a short human-readable calendar draft for confirmation.

    Never default to an arbitrary time. Preserve incomplete input verbatim
    for manual review and require a second, explicit calendar action.
    """
    import datetime as dt
    if len(raw.encode())>78:
        return raw
    match=re.fullmatch(EVENT,raw,flags=re.I)
    if not match:
        return raw
    leading,day,when,trailing,person=match.groups()
    if leading and (trailing or person):
        return raw
    when=clock(when)
    if not when:
        return raw
    reference=now or dt.datetime.now()
    day=day.lower()
    try:
        index=EVENT_DAY.get(day)
        if index is None:
            date=dt.date.fromisoformat(day)
        else:
            delta=((index-10-reference.isoweekday()-1)%7+1) if index>=11 else index
            date=reference.date()+dt.timedelta(days=delta)
        local=dt.datetime.combine(date,dt.time.fromisoformat(when))
        instant=local.replace(tzinfo=reference.tzinfo)
        # Both folds must describe the same UTC instant, with a round trip
        # through local time. This also handles the spring-forward gap.
        stamp=instant.timestamp()
        if (stamp<=reference.timestamp() or instant.replace(fold=1).timestamp()!=stamp or
                dt.datetime.fromtimestamp(stamp,reference.tzinfo).replace(tzinfo=None)!=local):
            return raw
    except (ValueError,OverflowError,OSError):
        return raw
    title=leading or trailing or EVENT_NAME[lang]+(" "+person if person else "")
    display=f"{date.isoformat()} {when} · {title}"
    return display if len(display.encode())<=78 else raw


def parse(question):
    if len(question.encode()) > 8192:
        return None
    text = " ".join(question.split()).strip("¡¿!.? ").replace("’", "'")
    text = re.sub(r"^(?:(?:hey|ei|oye|ehi) )?mic[aà][,.]? ", "", text, flags=re.I)
    for code, pattern in RULES:
        match = re.fullmatch(pattern, text, flags=re.I)
        if match:
            value = (match.group(1) or "").strip() if match.groups() else ""
            if code=="C":
                value="-"
            if code in ("A","K"):
                value=clock(value)
                if value is None:
                    return "t",""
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
    "j": ("No upcoming timed appointments in the synced calendar.", "No hay próximas citas con hora en la agenda sincronizada.", "No hi ha cap cita amb hora pendent a l’agenda sincronitzada.", "Non ci sono altri appuntamenti con orario nell’agenda sincronizzata."),
    "o": ("No appointment is in progress.", "No tienes ninguna cita en curso.", "No tens cap cita en curs.", "Nessun appuntamento in corso."),
    "nextToday": ("Today","Hoy","Avui","Oggi"),
    "nextTomorrow": ("Tomorrow","Mañana","Demà","Domani"),
    "nextSoon": ("in","dentro de","d’aquí a","tra"),
    "nextMinute": ("minute","minuto","minut","minuto"),
    "nextMinutes": ("minutes","minutos","minuts","minuti"),
    "until": ("until","hasta","fins a","fino alle"),
    "z": ("Ask me from the watch.", "Pregúntamelo desde el reloj.", "Pregunta-m’ho des del rellotge.", "Chiedimelo dall’orologio."),
    "g": ("The watch could not provide this reading.", "No he podido leer el dato del reloj.", "No he pogut llegir la dada del rellotge.", "Non ho potuto leggere il dato dell’orologio."),
    "K": ("Alarm set on the watch.", "Alarma programada en el reloj.", "Alarma programada al rellotge.", "Sveglia impostata sull’orologio."),
    "A": ("Daily alarm set.", "Alarma diaria activada.", "Alarma diària activada.", "Sveglia giornaliera impostata."),
    "C": ("Daily alarm disabled.", "Alarma diaria desactivada.", "Alarma diària desactivada.", "Sveglia giornaliera disattivata."),
    "t": ("Give a time in 24-hour format.", "Indica la hora en formato de 24 horas.", "Indica l’hora en format de 24 hores.", "Indica l’ora in formato 24 ore."),
    "q": ("No match in the notes enabled for voice search.", "No he encontrado coincidencias en las notas activadas para la voz.", "No he trobat cap coincidència a les notes activades per a la veu.", "Nessun risultato nelle note abilitate per la ricerca vocale."),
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
