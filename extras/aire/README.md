# Aire

Cinc esferes MICA2 independents per a la pantalla rodona de 466 × 466. Cada fitxer conté el fons, les agulles, la data i la vista de repòs. Pocket inclou les cinc esferes al catàleg. Només les que triïs ocupen espai al rellotge.

| Esfera | Fons | Bytes al rellotge | Codi de confirmació |
| --- | --- | ---: | --- |
| [Litoral](aire_litoral.micaface) | Mar turquesa i sorra de corall | 11 694 | `791c1826` |
| [Brasa](aire_brasa.micaface) | Dunes de coure | 11 687 | `b5ec0fe6` |
| [Bosc](aire_bosc.micaface) | Avets entre la boira | 11 736 | `0e51eb2e` |
| [Òrbita](aire_orbita.micaface) | Alba sobre l’horitzó | 11 688 | `e0ee34b1` |
| [Iris](aire_iris.micaface) | Pètals violeta | 11 686 | `dd7d54ac` |

## Instal·lació des del catàleg

La **beta 10** de micaOS redueix la feina de dibuixar els fons en lliscar. El canvi és al motor del rellotge. Si ja hi tens una esfera Aire, [actualitza el firmware](../../docs/pocket-copies-ota.md) i conserva l’esfera instal·lada.

A Mica Pocket 0.9.0-rc15.17.1, obre **Rellotge → Catàleg → Esferes**, tria una de les cinc esferes i toca **Instal·la i activa**. Confirma el canvi a la Mica. Amb USB beta 5 també pots obrir **Apps → Catàleg → Explora per Wi-Fi → Esferes** al rellotge sense el mòbil.

Per activar-ne una altra o desinstal·lar-la, obre **Catàleg → Instal·lats** al mòbil o al rellotge. Consulta la [guia del catàleg](../../docs/cataleg.md).

## Importació manual en versions anteriors

1. Descarrega un fitxer `.micaface` de la [publicació de Pocket](https://github.com/borborborja/micaOS/releases/tag/pocket-v0.9.0-rc15.4) al mòbil.
2. Desbloqueja la Mica i connecta-la per Bluetooth. A Pocket entra a **Rellotge → Apps i mascotes → Crea → Importa**.
3. Tria el fitxer, prem **Instal·la i activa**, comprova el codi i accepta el canvi al rellotge.

A **Crea → Esferes instal·lades** pots activar-ne una altra o prémer **Retira**. Hi ha quatre places per a esferes pròpies. Conserva els fitxers al mòbil si vols tornar a instal·lar-les. La Mica només desa la versió compilada.

## Ús

Toca l’hora per obrir les alarmes i la data per veure l’agenda d’avui. Les dues zones segueixen la posició del text quan es desplaça per deixar passar les agulles. La vista s’actualitza cada minut. En repòs només es mostra l’hora si tens activada la pantalla ambiental.

## Comprovacions des de l’arrel del projecte

```sh
node sdk/mica.cjs check extras/aire/*.micaface
tools/simulator.sh
node extras/aire/comprova.cjs
```

Si ja tens `build/simulator/web.wasm` al dia, pots ometre el segon pas. La prova recorre un dia sencer de cada esfera i comprova les accions tàctils amb el motor del simulador. Per editar-les, consulta la [guia de MICA2](../../docs/mica2.md).
