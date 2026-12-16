#!/usr/bin/env python3
"""Measure short-utterance routing on *synthetic* speech, without a microphone or a chat account.
Every line lists the expected intent, actual intent and the ASR text. The score does
not measure entity correctness or word error rate. Never execute recognized actions.
"""
import argparse
import asyncio
import json
from pathlib import Path
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools/openclaw"))
import assistant
import intents


CA=[
    ("Busca a les meves notes la biblioteca.","q"),
    ("Cerca a les notes el pressupost de març.","q"),
    ("Mica, busca a les notes el pressupost.","q"),
    ("Afegeix llet a la llista de la compra.","S"),
    ("Recorda’m en quinze minuts que he de regar.","B"),
    ("Recorda que em dic Josep.","M"),
    ("Què tinc a la llista de la compra?","s"),
    ("Quin temps farà demà a Figueres?","?"),
    ("Temporitzador de cinc minuts.","T"),
    ("Bon dia! Quin és el resultat de dos més dos? Respon en català.","?"),
    ("Crea una cita per anar al metge.","E"),
    ("Escriu al diari que avui he sortit a passejar.","D"),
    ("Quins recordatoris tinc?","r"),
    ("Què tinc avui?","a"),
    ("Avisa’m d’aquí a dues hores que cal sortir.","B"),
    ("Pots canviar-me el nom del fitxer?","?"),
]
EXTRA={
    "ca":[("Posa un temporitzador de nou minuts.","T"),("Busca el contracte a les meves notes.","q"),
          ("Apunta ous a la llista de la compra.","S"),("Quants anys té un segle?","?"),
          ("Recorda’m trucar a la mare d’aquí a deu minuts.","B"),("Què vol dir la paraula llum?","?")],
    "es":[("Pon un temporizador de cinco minutos.","T"),("Busca en mis notas el contrato.","q"),
          ("Añade manzanas a la lista de la compra.","S"),("¿Qué hora es en Tokio?","?"),
          ("Recuérdame en diez minutos llamar a María.","B"),("¿Qué tengo hoy?","a")],
    "en":[("Set a timer for five minutes.","T"),("Find the contract in my notes.","q"),
          ("Add apples to my shopping list.","S"),("What is the capital of Italy?","?"),
          ("Remind me in ten minutes to call John.","B"),("What do I have today?","a")],
    "it":[("Avvia un timer di cinque minuti.","T"),("Cerca nelle mie note il contratto.","q"),
          ("Aggiungi il latte alla lista della spesa.","S"),("Qual è la capitale della Francia?","?"),
          ("Ricordami tra dieci minuti di chiamare Marco.","B"),("Cosa ho oggi?","a")],
}


AGENDA={
    "ca":[("Quina és la pròxima cita?","j"),("Què tinc ara mateix?","o"),("On és la propera reunió?","j")],
    "es":[("¿Cuándo es mi próxima cita?","j"),("¿Qué tengo ahora?","o"),("¿Dónde es mi próxima reunión?","j")],
    "en":[("When is my next meeting?","j"),("What is on my calendar now?","o"),("Where is my next appointment?","j")],
    "it":[("Quando ho il prossimo appuntamento?","j"),("Cosa ho adesso?","o"),("Dov’è la prossima riunione?","j")],
}
FACTS={
    "ca":[("Quina hora és?","h"),("Quin dia som avui?","d"),("Quina bateria em queda?","p"),
          ("A quina hora tinc el despertador?","c"),("Quin temps fa?","y")],
    "es":[("¿Qué hora es?","h"),("¿Qué día es hoy?","d"),("¿Cuánta batería me queda?","p"),
          ("¿A qué hora tengo la alarma?","c"),("¿Qué tiempo hace?","y")],
    "en":[("What time is it?","h"),("What day is it today?","d"),("How much battery is left?","p"),
          ("What time is my alarm?","c"),("What's the weather like?","y")],
    "it":[("Che ore sono?","h"),("Che giorno è oggi?","d"),("Quanta batteria mi rimane?","p"),
          ("A che ora è la sveglia?","c"),("Che tempo fa?","y")],
}

ALARMS={
    "ca":[("Desperta’m a les set del matí.","K07:00"),("Posa una alarma a dos quarts de nou.","K08:30"),
          ("Desperta’m cada dia a les sis i mitja.","A06:30"),("Desactiva l’alarma diària.","C-")],
    "es":[("Despiértame a las siete de la mañana.","K07:00"),("Pon una alarma a las siete y cuarto.","K07:15"),
          ("Despiértame a las seis y media cada día.","A06:30"),("Desactiva la alarma diaria.","C-")],
    "en":[("Wake me up at seven.","K07:00"),("Set an alarm for seven thirty.","K07:30"),
          ("Set a daily alarm for six thirty.","A06:30"),("Turn off my daily alarm.","C-")],
    "it":[("Svegliami alle sette.","K07:00"),("Imposta una sveglia alle sette e mezza.","K07:30"),
          ("Svegliami ogni giorno alle sei e mezza.","A06:30"),("Disattiva la sveglia giornaliera.","C-")],
}

async def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("weights",type=Path)
    parser.add_argument("--binary",type=Path,help="Path to the packaged mica-whisper executable.")
    parser.add_argument("--extra",action="store_true",help="24 additional samples in four languages.")
    parser.add_argument("--agenda",action="store_true",help="12 current and upcoming appointment questions.")
    parser.add_argument("--facts",action="store_true",help="20 single readings from the watch in four languages.")
    parser.add_argument("--alarms",action="store_true",help="Compare the requested clock time in each language.")
    args=parser.parse_args()
    if args.binary:
        assistant.helper=lambda name: str(args.binary.resolve()) if name=="mica-whisper" else None
    with tempfile.TemporaryDirectory() as temp:
        config=Path(temp)/"config.json"
        config.write_text(json.dumps(dict(provider="commands",whisper=str(args.weights.resolve()),tts="say")))
        speech=assistant.Pipeline(config)
        speech.check()
        for lang,cases in (AGENDA if args.agenda else FACTS if args.facts else ALARMS if args.alarms else EXTRA if args.extra else {"ca":CA}).items():
            score=0
            for reference,expected in cases:
                source=await speech.speak(reference,lang)
                text=await speech.transcribe(source,lang,live=True)
                actual,value=intents.parse(text) or ("?","")
                score+=int(expected==(actual+value if args.alarms else actual))
                print(lang,expected,actual,reference,"→",text,"|",value,flush=True)
            print(f"{lang} · {score}/{len(cases)} intent labels matched",flush=True)


if __name__=="__main__":
    asyncio.run(main())
