# TableCall — Guida alla presentazione

Guida sintetica per esporre il progetto a una platea.
Tempo target: **5 minuti**. Ogni blocco corrisponde a circa **1 minuto** di parlato.

---

## Blocco 1 — Cos'è (apertura, 30 secondi)

> "TableCall è una **lampada da tavolo intelligente per ristoranti**.
> Fa due cose insieme: dà luce d'ambiente al tavolo e permette al cliente di chiamare il cameriere con un tocco."

**Frase chiave da ricordare:**
"Una lampada per illuminare il tavolo, un pulsante per chiamare il cameriere."

---

## Blocco 2 — Il problema che risolve (1 minuto)

Nei ristoranti pieni il cliente alza la mano, aspetta, si spazientisce.
Il cameriere non sa **chi ha chiamato per primo** né **quale tavolo ha più fretta**.

**TableCall risolve due cose:**
1. Il cliente chiama senza alzarsi né cercare lo sguardo del cameriere.
2. Il cameriere vede a colpo d'occhio **chi servire prima**, perché ogni lampada cambia colore in base alla posizione in coda.

---

## Blocco 3 — Come funziona per il cliente (1 minuto)

1. Il cliente **tocca il coperchio in alluminio** della lampada.
2. La lampada **cambia colore** e si mette in coda.
3. Il colore dice al cameriere quanto è urgente:
   - **Verde** → è il primo della coda (vai subito)
   - **Blu** → è il secondo
   - **Rosso** → terzo o oltre
4. Quando il cameriere arriva, conferma dal **tablet/telefono** e la lampada torna alla luce calda d'ambiente.

**Trucco mnemonico per i colori:**
"Verde = via libera, vai. Blu = aspetta un attimo. Rosso = fila."
(È **al contrario** del semaforo, e questo è voluto: il cameriere cerca il verde.)

---

## Blocco 4 — Hardware (1 minuto)

La lampada è un cilindro di **alluminio anodizzato nero** (Ø 100 mm) con una **finestra trasparente in PETG** che fa passare la luce e il segnale radio.

**I 5 pezzi principali da nominare:**

| Componente | A cosa serve |
|---|---|
| **Seeed XIAO ESP32-C3** | Il "cervello": microcontrollore con WiFi |
| **Anello di LED WS2812B** | Luce RGB programmabile, ogni LED si controlla singolarmente |
| **Sensore touch TTP223** | Rileva il tocco sotto al coperchio in alluminio |
| **Batteria LiPo 3000 mAh** | Alimenta la lampada (ricarica USB-C) |
| **Diffusore PETG opalino** | Diffonde la luce e lascia passare il segnale radio |

**Curiosità da raccontare:**
L'alluminio blocca il WiFi. Per questo c'è una **finestra di plastica**: senza quella, le lampade non si parlerebbero.

---

## Blocco 5 — La rete fra lampade (1 minuto, la parte "wow")

Le 6 lampade del ristorante **parlano fra loro** via **ESP-NOW**, un protocollo radio diretto (senza router WiFi).

**Come funziona:**
- Una lampada viene eletta **"master"** e tiene la lista della coda.
- Quando qualcuno tocca, manda un messaggio: "Sono in coda".
- Il master ordina la coda e dice a ogni lampada **di che colore diventare**.
- Se il master si spegne, le altre **eleggono un nuovo master** automaticamente.

**Frase chiave:**
"Le lampade formano una piccola rete fra loro, senza bisogno del WiFi del ristorante."

---

## Blocco 6 — Numeri chiave (30 secondi, per chiudere)

Da dire come "carte da gioco" finali per impressionare la platea:

- **60 giorni** di autonomia (la lampada va in deep sleep quando spenta)
- **< 10 ms** di latenza fra tocco e aggiornamento della coda
- **6 lampade** in rete, scalabile fino a ~20
- **~46 €** di componenti per lampada
- **IP54** di tenuta (resiste a schizzi d'acqua e polvere)

---

## Schema delle domande probabili (preparati così)

**D: Cosa succede se la batteria si scarica?**
R: La lampada lampeggia rossa lentamente quando scende sotto 3.5 V. Si ricarica via USB-C in qualche ora.

**D: Cosa succede se un cliente tocca per sbaglio?**
R: C'è un anti-falso-tocco: un tap involontario di pochi millisecondi viene ignorato. Per spegnere una chiamata sbagliata basta tenere il dito **8 secondi** (gesto volontario, impossibile per caso).

**D: Perché ESP-NOW e non WiFi normale?**
R: ESP-NOW è più veloce, consuma meno, e non dipende dal router del ristorante: se cade la rete, le lampade continuano a funzionare.

**D: Come si spegne la lampada?**
R: Solo da web app (dashboard del personale). Si accende solo con il tocco. Questa asimmetria è voluta: il cameriere posiziona la lampada toccandola, e a fine servizio spegne tutte le lampade in un colpo dal tablet.

---

## Mappa mentale (per memorizzare l'ordine)

```
COS'È  →  PROBLEMA  →  CLIENTE  →  HARDWARE  →  RETE  →  NUMERI
(30s)     (1min)        (1min)      (1min)       (1min)   (30s)
```

**Trucco:** ogni blocco inizia con una **domanda** che ti fai mentalmente:
1. "Cos'è?" — una lampada smart
2. "A che serve?" — chiamare il cameriere
3. "Come la usa il cliente?" — tocca e aspetta il colore
4. "Com'è fatta dentro?" — 5 pezzi
5. "Come parlano fra loro?" — ESP-NOW + master
6. "Quanto è buona?" — numeri

---

## Tre cose da NON dimenticare

1. **L'alluminio blocca il WiFi** → serve la finestra in PETG. (Dettaglio che fa capire l'attenzione progettuale.)
2. **Verde = primo della coda**, non rosso. (Spiega che è la scelta opposta al semaforo, per il colpo d'occhio del cameriere.)
3. **Si accende col tocco, si spegne dal web**. (Mostra che è un sistema pensato per il personale, non solo per il cliente.)
