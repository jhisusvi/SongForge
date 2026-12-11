# Pillo Studio

DAW personal para Windows con el asistente de IA **Jhivi**. Todo corre en tu PC (sin nube).

## Instalar
- Se compila solo en GitHub (workflow *Build Pillo Studio*). Al terminar:
  - **Releases > "Pillo Studio (ultima version)"**: descarga `PilloStudio-Setup.exe` y ejecútalo.
    Instalar encima de una versión anterior conserva tus proyectos.
  - O en *Actions*, el artefacto `PilloStudio-windows` (versión portátil) / `PilloStudio-Setup`.
- Los archivos `.pillo` se asocian a Pillo Studio (doble clic para abrir).

## Qué hace
| Área | Funciones |
|---|---|
| Grabar y mezclar | Hasta 16 canales, grabar, importar, volumen, pan, reverb, mixer, plugins VST3 e instrumentos, MIDI y piano roll |
| Edición de clips | Seleccionar tramo y **Edición**: copiar, cortar, pegar, duplicar, ±3 dB, fundidos, invertir, normalizar. **Deshacer / Rehacer audio** (5 pasos) |
| Automatización | FX del canal > *Automatización*: curvas de volumen y pan dibujadas sobre el tiempo |
| Tono del canal | FX > *Tono*: filtro de graves (80 Hz) y compresor suave/medio/fuerte |
| Afinar y tempo | FX > *Afinar la voz* (por escala, nota a nota) y *Ajustar al tempo del proyecto* (con detección de BPM) |
| Mezcla asistida | **Mezcla / Master**: Jhivi analiza, propone niveles, limpieza y compresión; tú aceptas o deshaces |
| Jhivi | Órdenes en español; con Ollama (`Instalar_Cerebro.bat`) entiende frases libres, escribe letras y compone melodías y acordes |
| Separar pistas | Demucs (`Instalar_Separador.bat`): voz, batería, bajo, otros |
| Audio a MIDI | Saca las notas de un canal y las abre en el piano roll |
| Voces | Botón **Voces** (`Instalar_Voz.bat`): voces de muestra (una o varias), entrenar tu voz con porcentaje de avance, *Probar voz (10 s)*, armonías, exportar/importar `.pillovoz` |
| Plantillas | Botón **Nuevo**: Rap/Trap, Pop, Reggaetón, Lo-fi, voz sobre un beat |

## Ejemplos para Jhivi
"sube la voz", "más reverb a la voz", "mezcla y master", "separa la voz", "cambia la voz del canal 1",
"hazme una melodía en la menor", "escribe una letra de trap sobre ...", "deshacer".

## Notas
- Para afinar y pasar a MIDI funciona mejor una voz sola: usa antes *Separar en pistas*.
- Entrenar una voz usa la tarjeta gráfica y tarda de 30 a 90 min; no cierres Pillo Studio.

## v72
- **Clips**: el audio de cada canal son clips que se mueven (también a otro canal), se recortan sin perder nada, llevan fundidos en las esquinas (fundido cruzado al solaparse), volumen propio, duplicar, silenciar y borrar. Tecla S divide en el cursor; clic derecho = menú del clip. Shift + arrastrar mueve el canal entero. Se guardan en el proyecto.
- **Grabación por tomas**: botón Bucle (marca el tramo con Shift + arrastrar en la regla); al grabar, cada vuelta es una toma y en el menú del clip eliges cuál suena en cada trozo. Botón Pinchar: solo se graba dentro del tramo. Grabar ya no borra lo de debajo.
- **Compensación de latencia** de los plugins (también por los buses); se ve en el botón FX.
- **Drivers ASIO** (Dispositivos de audio → Tipo) y Pillo recuerda la tarjeta elegida.
- **Envíos**: 4 por canal, antes o después del fader, y "Nuevo bus de reverb" en un clic (botón Envíos del mezclador).
- **Automatización de plugins**: cualquier parámetro, dibujando la curva o con "Grabar movimientos".
- **Deshacer**: hasta 100 pasos por canal.
- **Voces mixtas** nueva: muestra de la canción, hasta 4 voces preparadas y mezcla en directo con porcentaje por botones, graves, medios, agudos, brillo, textura, saturación, aire, ancho, panorama, tono y formante; crear canal o guardar como voz.
- Ventanas de plugins de Pillo, mezclador y módulos se pueden maximizar.

## v71
- **Pillo Canta, moverse y zoom**: la rueda del ratón hace zoom a lo ancho donde está el ratón; Ctrl + rueda, zoom a lo alto; Mayús + rueda, a los lados; Alt + rueda, arriba/abajo. Barra para subir y bajar a la derecha (además de la de abajo).
- **Pillo Canta, regla de tiempo**: clic (o arrastrar) en la regla de arriba del piano roll o en la de Pistas para ir a cualquier punto; la línea dorada marca dónde va la reproducción también en las pistas.
- **Pillo Canta, barra espaciadora**: reproducir / parar con la ventana abierta.
- **Pillo Canta, botón M en cada carril**: silencia la melodía guía (Voz principal), el audio del proyecto o la voz de referencia, que ahora también suena al reproducir.
- **Pillo Canta, ventana**: botones de minimizar y de ampliar a pantalla completa.
- **Pillo Canta, curvas de expresión** (panel de abajo, botón "Curvas" para mostrarlo u ocultarlo): Tono (±2 semitonos, se ve en la curva y suena en la guía), Aire, Falsete, Tensión, Energía, Formante y Vibrato (0x a 2x). Lápiz, línea y goma; Reset por pestaña. Se aplican al generar la voz.
- **Pillo Canta, Respiración**: pestaña con bloques de respiración ("Añadir resp." la pone antes de la nota elegida); se mueven, se alargan por el borde, arriba/abajo cambia la fuerza y clic derecho la borra. Se oyen en la voz generada.
- **Pillo Canta, fonemas**: encima de cada nota se ven como [k][e]; doble clic encima para cambiarlos (en dorado los cambiados; vacío = volver a los de la letra).
- **Pillo Canta, herramienta Vibrato**: clic en una nota para ponerle vibrato; arrastrar arriba/abajo = más o menos, izquierda/derecha = más lento o rápido.
- **Pillo Canta, herramienta Modulación del tono**: arrastrar sobre una nota; izquierda/derecha = transición más corta o larga desde la nota anterior, arriba/abajo = cuánto se pasa al llegar.
- **Pillo Canta, varias notas a la vez**: con la flecha, arrastra en vacío para seleccionar con un rectángulo; Ctrl o Mayús + clic añade o quita; Ctrl + A todas. Se mueven, alargan, borran y ajustan (perillas de la derecha) todas juntas.

## v70
- **Nuevo: Pillo Doble** (doblador de voces): hasta 4 copias de la voz, cada una con ganancia, panorama, retardo, afinación en cents, movimiento y velocidad; señal directa, realimentación, EQ de graves/agudos para las copias y salida. Pantallas de campo estéreo, retardo/afinación y EQ. 6 presets.
- **Nuevo: Pillo Hueco** (hace sitio a otro canal): en "Canal que manda" eliges el canal que debe destacar (por ejemplo la voz) y baja en este canal solo esas frecuencias, en 16 bandas y sin latencia. Cantidad, Desde/Hasta, Congelar, Dónde (centro/lados, L/R o M/S), Ataque y Liberación; pantalla en vivo. 4 presets.
- El motor ahora pasa el audio de cada canal a los plugins de otros canales (sidechain), para Pillo Hueco.
- Instalar_Voz_Limpia.bat vuelve a poner torch con GPU después de instalar el separador, y nuevo **Arreglar_Voz_Limpia.bat** para quien ya lo instaló (la separación iba por el procesador y era muy lenta).

## v69
- Arreglado: abrir **Pillo Canta** cerraba Pillo Studio cuando el proyecto no tenía audio (la detección de tonalidad se llamaba a sí misma sin parar).
- Arreglado: **Separar voz limpia (para entrenar)** hacía "Audio a MIDI" (las dos opciones del menú FX compartían número).

## v68
- **Pillo Canta, Voz de referencia** (tercer carril, debajo de Proyecto): clic y sube una voz limpia (archivo o un canal del proyecto). Pillo la pasa a **notas** en el piano roll (ignora el vibrato y los adornos muy cortos, rejilla de 1/16) y, si quieres, saca también la **letra** con Whisper y la reparte en sílabas sobre las notas (las notas extra de una palabra quedan como "+"). Lo que había antes se guarda en SongForge\canta\antes_de_referencia.json.

## v67
- **Nuevo: Separar voz limpia (para entrenar)** en el menú FX de un canal. Saca la voz principal con 3 pasadas de modelos Roformer en tu GPU: 1) voz / instrumental, 2) quita coros y voces de fondo, 3) quita reverb y eco. Crea los canales "voz limpia", "coros" e "instrumental" y te dice dónde está el archivo para entrenar. Se instala una vez con **Instalar_Voz_Limpia.bat** (entorno propio, descarga unos 3-4 GB).
- **Entrenar una voz ahora revisa los clips antes**: aparta los que tienen música o batería coladas, poca voz o están repetidos (quedan en la carpeta "descartados" de la voz, no se borran) y elige como muestra el clip limpio más largo.
- **Nombre del proyecto siempre a la vista**: arriba a la derecha y en la barra de la ventana ("Proyecto: mi_cancion"); si no está guardado, en rojo "Nuevo (sin guardar)".
- **Plantillas de mezcla en el Mixer** (botón **Plantillas** en el Master): guarda con un nombre volúmenes, panoramas, reverb, filtro, compresor, ruteo y efectos de cada canal más el master, y ábrela en otro proyecto (empareja los canales por nombre y si no, por orden). Se guardan en SongForge\plantillas_mezcla.
- **Pillo Canta**: ahora suena. Clic en el teclado del piano roll para oír la nota, las notas suenan al dibujarlas o moverlas, y con **Oír guía** la melodía suena al reproducir junto al proyecto.
- **Pillo Canta, afinador**: detecta la tonalidad del instrumental del proyecto (Auto) o la eliges tú; las filas fuera de la escala salen oscuras, **Afinar** hace que las notas nuevas o movidas caigan en la escala y **Ajustar escala** corrige de una vez las que estén fuera.
- **Pillo Canta, zoom como en la playlist**: barra de desplazamiento abajo y botones - / + (acercar o alejar a lo ancho) y ↕- / ↕+ (más o menos notas a lo alto); también Ctrl + rueda.
- **Pillo Canta, goma**: herramienta nueva junto al lápiz para borrar notas (clic o arrastrar sobre ellas); también con clic derecho o la tecla Supr.
- Entrenamiento en la nube más robusto: sigue en la nube aunque el PC se suspenda o pierda la conexión un momento; y arreglado el arranque (protobuf / torch).

## v66
- **Nuevo: Pillo Canta** (botón arriba, junto a Generar canción): un cantante virtual. Dibujas la melodía en el piano roll, escribes la letra (sílabas con guion: guí-a, no-che; **+** alarga la vocal anterior) y pulsas **Repartir**, o pides la letra a Jhivi con **Escribir con Jhivi**. **Generar voz** crea una voz guía que canta tus notas exactas (con transiciones y vibrato) y la pasa por la voz que elijas del módulo de Voces (mejor una entrenada). El resultado llega como canal nuevo, empezando en el compás 1.
- Estilos vocales mezclables (Suave, Urbano, Potente, Susurro: tono, timbre y dicción) y ajustes por nota (vibrato, velocidad, respiración, tensión, transición) más género.
- Rueda del ratón: mover a los lados; Mayús + rueda: subir/bajar; Ctrl + rueda: zoom; doble clic: cambiar la sílaba; Supr: borrar nota. Las notas se guardan solas.
- Usa las voces de Windows en español para las sílabas y el entorno de voz (Seed-VC); la primera vez instala pyworld automáticamente.

## v65
- **Nuevo efecto Pillo Voz Pro**: canal de voz en 4 módulos con estilos (flechas < >), encendido y nivel propios. DINÁMICA (Limpio, Válvula, FET, Válvula + FET, Óptico: puerta, compresión, color, de-esser y foco), TONO (Natural, Claro, Cálido, Brillante, Al frente: graves, medios, agudos, aire, cortes), ESPACIO (8 estilos: reverb, duración, delay a tempo y ducking de cada uno) y EFECTOS (Coro, Doble, Ensanchar, Flanger, Radio, Lo-Fi; antes o después del espacio). 6 presets.
- **Nuevo efecto Pillo Vocal FX** (fondo blanco, fila de 8 módulos arriba y 3 secciones):
  1. AFINACIÓN Y TONO: afinador (nota, escala, buscar tono, teclado de notas permitidas, velocidad, profundidad) y cambio de tono (tono, formante aproximado, En vivo / Mezcla).
  2. CANAL: Analógico (Vintage, Moderno, Cinta, Válvula; color, saturar, estado sólido), Dinámica (Enfocada, Suave, Agresiva, Nivelada; puerta, de-esser, comprimir, orden DIN→EQ / EQ→DIN) y EQ (Rango completo, Brillante, Cálida, Al frente; ganancia, escala, barro, agudos, aire).
  3. EFECTOS: Modulación, Delay (con envío a la reverb) y Reverb, con FX Duck.

## v64
- **Generar canción, nueva ventana al estilo de Suno**: modos **Sencillo** (describes la canción y la IA escribe estilo y letra) y **Avanzado**; "En mi PC" o "En la nube" arriba a la derecha; botones **+ Audio** (canción o instrumental de referencia: toma su estilo y sonido), **+ Voz** (una de tus voces del módulo de Voces o un artista: al terminar separa y cambia la voz) y **+ Inspo** (ideas de estilo).
- **Letra, Estilos y Más opciones** son secciones desplegables con resumen y papelera. Letra: Instrumental y "Escribir con Jhivi". Estilos: etiquetas para pulsar. Más opciones: Excluir estilos, Voz (Hombre/Mujer), Duración (Personalizada/Auto), Modo Max, Rareza, Influencia del estilo, Variedad, Separar en pistas y Cambiar la voz.
- Cada vez que creas salen **2 versiones**. Todo queda en **Tus canciones** (a la derecha, se guarda): Escuchar o "+ Al proyecto".
- Excluir estilos ahora funciona de verdad con Modo Max (negativo del modelo de lenguaje).

## v63
- **Generar canciones en la nube** (opcional): en "Generar canción" hay una casilla nueva **Generar en la nube (Modal, más rápido)**. Usa ACE-Step 1.5 en una GPU L40S de Modal con las mismas opciones que en tu PC; la GPU se queda encendida 5 minutos por si pides otra y luego se apaga sola. Usa la misma cuenta que el entrenamiento de voces: vuelve a ejecutar **Instalar_Nube.bat** (ahora también sube el generador a tu cuenta).

## v62
- **Nuevo efecto Pillo Magia**: toque final de una perilla para bus o master. Cantidad mueve a la vez una curva de tono, compresión en 3 bandas, saturación suave y volumen; EQ de Agudos / Medios / Graves, limitador con techo, medidores de entrada, salida y reducción por banda. Presets: Inicial, Bus de voces, Bus de batería, Master suave y Master fuerte.
- **Nuevo efecto Pillo EQ Pro**: ecualizador de 8 bandas con analizador. Doble clic = nueva banda, arrastrar = Hz y dB, rueda = ancho, clic derecho = tipo o quitar. Tipos: Campana, Estante bajo / alto, Corte de graves / agudos (12, 24 o 48 dB/oct), Notch y Banda. Presets: Plano, Voz limpia, Bombo y bajo, Quitar ruido de 50 Hz.
- **Nuevo efecto Pillo FET**: compresor rápido de transistor. Entrada / Salida, Ataque y Liberación de 1 a 7, ratios 4, 8, 12, 20 y TODOS, medidor de aguja (reducción, entrada o salida), Auto ganancia, Carácter Limpio / Clásico y Mezcla. Presets: Inicial, Voz al frente, Batería aplastada, Bajo firme y Paralelo TODOS.

## v61
- **Nuevo efecto Pillo Reverb**: reverb completa con 7 tipos (Hall, Iglesia, Placa, Cuarto 1, Cuarto 2, Ambiente y No lineal) y 3 tamaños; Predelay, Difusión, Duración, Agudos cola, Filtro salida, Corte graves y Mezcla; dibujo de la cola y medidores de entrada y salida con su ganancia. Presets: Hall grande, Placa para voz, Cuarto natural, Iglesia, Ambiente corto y Bombo no lineal.
- **Nuevo efecto Pillo Rebote**: delay analógico con tiempo en ms o por notas (normal, con punto, tresillo), botón TAP, Groove, Feel, modos Simple / Doble / Ping-Pong / Ritmo, Corte graves y agudos, Saturación y 6 estilos (Cinta de estudio, Analógico, Digital, Lo-Fi, Radio, Cinta vieja). Línea de tiempo con las repeticiones. Presets: Eco de voz 1/4, Slapback, Ping-Pong con punto, Doble ancho, Radio vieja y Ritmo de tresillos.
- Arreglado: las pantallitas de opciones de los efectos (Pillo Eco y otros) no siempre cambiaban al pulsarlas. Los nombres con tilde se ven bien en mayúsculas.

## v60
- **Nuevo efecto Pillo Color**: ecualizador de armónicos de 5 bandas. Al subir una banda la satura y le añade armónicos (colores Suave, Válvula, Cinta o Brillo); al bajarla recorta limpio. Cada banda trabaja en Estéreo, Centro o Lados. Curva con puntos de colores (arrastrar = Hz y dB, rueda = ancho, doble clic = 0 dB), tabla de valores que se arrastran, Entrada, Salida, Mezcla e Intensidad (Sutil, Normal, Fuerte). Funciona a 2x de muestreo para que no ensucie los agudos. Presets: Plano, Voz con aire, Voz con cuerpo, Bajo que se oye y Master brillante.

## v59
- **Nuevo efecto Pillo Espacio**: coloca la voz en el espacio. Deslizador **Delante / Atrás** (presencia y cercanía o más oscura, más baja y con más ambiente) y **Arriba / Abajo** (más brillo o más calidez), y tres espacios: **Cuarto, Estudio y Sala**. En el centro, un escenario con la voz como una luz que puedes arrastrar (doble clic = centro), con anillos que muestran los rebotes. Presets: Centro, Un poco atrás, Coros atrás, Al frente, Arriba y brillante y Lejos en la sala.

## v58
- **Entrenar voces en la nube** (opcional): en Voces > "+ Entrenar una voz" hay una opción nueva **Dónde entrenar: En la nube (Modal, más rápido)**. Sube los audios, entrena en una GPU A100 y descarga el modelo a tu PC; al terminar los audios se borran de la nube. Se configura una vez con **Instalar_Nube.bat** (cuenta gratis en modal.com; con tarjeta añadida Modal regala 30 $ de crédito al mes). "En mi PC" sigue igual que siempre.

## v57
- **Vista general de la canción** encima de la línea de tiempo de la playlist (como en el piano roll): todos los canales en pequeño, la línea roja de reproducción y un recuadro con la parte que estás viendo. Clic o arrastrar para ir a esa parte; la rueda del ratón encima te mueve a los lados (cuando tienes zoom). Se activa y desactiva en **Vista > Vista general de la canción**.
- **Micrófono en el chat de Jhivi**: botón **Mic**, hablas, pulsas **Parar** (o para solo a los 30 s) y Jhivi entiende lo que dijiste y lo hace. La voz se pasa a texto en tu PC con Whisper (usa tu tarjeta gráfica). Hay que instalarlo una vez con **Instalar_Dictado.bat** (carpeta de SongForge, actualizada).

## v56
- **Hasta 15 efectos por canal** (antes 8), en el menú FX y en el mixer.
- **Guardar y abrir cadenas de voz**: en el menú FX del canal, "Guardar cadena de voz..." guarda todos los efectos del canal con sus ajustes y bypass en un archivo .cadena (por defecto en la carpeta SongForge/cadenas), y "Abrir cadena de voz..." la carga en el canal (sustituye sus efectos). Sirve para cadenas de grabación o de mezcla a tu gusto.
- Se quitan las opciones fijas "Cadena de voz para grabar" y "Cadena de voz 2".

## v55
- **Nuevo efecto Pillo Válvula**: compresor de válvula con medidor de aguja de la reducción de ganancia y válvulas que se encienden según la saturación. Controles: Entrada, Auto ganancia, Umbral, Ataque y Liberación (de lento a rápido), Graves (para que el bajo y el bombo no hagan bombear), Filtro de graves en la detección, Válvula (saturación), Ganancia, Mezcla (compresión en paralelo) y Activo. Trae 5 presets: Inicial, Voz suave, Voz al frente, Bus de coros y Paralelo gordo.

## v51
- **Boton Vista** (junto a Perfiles): aqui van las opciones de personalizacion. De momento: mostrar u ocultar la rejilla de los canales, su tamano (automatico segun el zoom, compases, negras, corcheas, semicorcheas o fusas) y "Rejilla mas visible". Se recuerda al cerrar y abrir Pillo.

## v50
- **Rejilla del tempo en los canales**: lineas de compas, pulso y subdivisiones (hasta 1/16 de pulso al acercar con el zoom) dentro de cada canal, para colocar a mano los picos del audio.
- **Canales mas pequenos**: el zoom vertical ahora tambien reduce el alto de los canales (se ocultan Rev y Pan al encogerlos).
- **Voz a tiempo mas limpia**: solo corta donde hay una pausa antes del ataque (no en mitad de una frase), alarga la cola en vez de dejar hueco, fundidos de 12 ms y maximo 80 ms por entrada.

## v49
- **Poner la voz a tiempo** (menu Edicion): detecta donde empieza cada silaba o frase de la grabacion y la mueve a la rejilla del tempo del proyecto (negras, corcheas o semicorcheas). Actua sobre el tramo seleccionado o, si no hay seleccion, sobre todo el canal. Mueve como maximo 100 ms por entrada y se puede deshacer con Deshacer audio. Antes comprueba que el BPM del proyecto sea el de la cancion.

## v48.1
- **Cuadrito de zoom vertical** en la playlist (arriba a la derecha, en la fila de la regla, encima de la barra vertical): rueda del raton encima, o arrastrar arriba y abajo. La rueda sobre la barra vertical tambien sigue funcionando.

## v48
- **Zoom de la playlist sin botones**, como en el piano roll: rueda sobre la regla de tiempo = zoom horizontal (doble clic en la regla = ver toda la cancion); rueda sobre la barra vertical de la derecha = zoom vertical (canales mas altos, el audio se ve mas grande). Tambien Ctrl + rueda sobre las ondas y Shift + rueda para moverte.

## v47.1
- Arreglado: el boton Mezcla / Master se salia de la ventana. La fila de botones ahora se ajusta al ancho y el zoom de la playlist se movio a la fila de la regla de tiempo (arriba a la izquierda de los canales).

## v47
- **Jhivi animado**: en reposo respira, parpadea y mueve el microfono como si cantara (de vez en cuando abre la boca y "canta"); al abrir el chat da saltitos y saluda con el micro; mientras trabaja (mezcla, generar cancion, IA, chat) se mueve al ritmo y aparecen tres puntos arriba a la derecha.

## v46
- **Referencia de mezcla y master**: en el menu Mezcla, "Elegir cancion de referencia" (una cancion ya terminada) y luego "Mezcla + master igualando la referencia" o "Solo master igualando la referencia". Pillo mide el volumen (LUFS) y el reparto de graves, medios, presencia y agudos de la referencia y ajusta el master para acercarse: volumen objetivo igual al de la referencia y un ecualizador de 5 bandas en el master (hasta 6 dB por banda). La mezcla de cada canal sigue siendo la automatica de siempre.

## v45
- **Pillo Tune**: arreglado el sonido entrecortado. Cuando no hay nada que corregir, la voz pasa por un camino directo; el desplazador de tono entra y sale con un fundido de 20 ms (antes volvia de golpe a su posicion y producia saltos de tono).

## v44
- **Quitar ruido** (menu Edicion): *Ruido 1* guarda como muestra el tramo seleccionado (un trozo de solo ruido, antes de que empiece el audio). *Ruido 2* limpia el tramo seleccionado (o todo el canal si no hay seleccion) restando ese ruido. Se puede deshacer con Deshacer audio.

## v43
- **Zoom en la playlist**: botones - / + / Ver todo junto a Mezcla / Master. Tambien Ctrl + rueda sobre las ondas, o la rueda sobre la regla de tiempo. Shift + rueda (o la barra de abajo) mueve la vista a izquierda y derecha; al reproducir, la vista sigue al cursor.
- **Mover audio o notas**: ahora se ve como la onda se desplaza mientras arrastras (con una sombra donde estaba).

## v19 - Instrumentos y efecto propios
Aparecen en el menu de instrumentos y de efectos junto a tus VST3 (no hace falta escanear nada):
- **Pillo Synth**: 2 osciladores, unisono, filtro con envolvente y LFO, delay, reverb y 10 presets.
- **Pillo Bass**: bajo electrico modelado (dedo / pua / slap), sub y overdrive, 4 presets.
- **Pillo Sampler**: arrastra un audio a su ventana y tocalo con el teclado (afinar, bucle, ADSR, filtro).
- **Pillo Tape**: efecto de cinta (saturacion, velocidad, wow/flutter, ruido).
Son disenos originales, no copias de plugins comerciales.

## v20 - Pillo Shape y nuevo Pillo Synth
- **Pillo Shape**: 4 ranuras de sonido en capas (cada una con nivel, envio a FX1, envio a FX2, mute y solo), mandos globales Attack/Decay/Release/Cutoff/FX1>FX2/Master, FX1 (delay sincronizado con el tempo) y FX2 (reverb). Cada ranura puede ser un sonido del Synth, un bajo o tu propio audio (arrastralo a la ranura).
- **Pillo Synth** con manejo tipo "ROMpler": pantalla con categorias y 45 sonidos, Filter Modifier, Amp Modifier, Master Filter, Delay, Reverb, Output y arpegiador. El boton "Editar sonido" abre los controles internos.
- Los mandos de todos los instrumentos internos tienen aspecto plateado nuevo.

## v29
- Boton **Guardar cambios** junto a Actualizar: guarda el proyecto actual sin preguntar (el boton del modulo de voces pasa a llamarse "Guardar voz").
- Efectos de voz propios: **Pillo Gate** (supresor de ruido), **Pillo Tune** (afinador por escala), **Pillo Key** (detecta la tonalidad y la envia a Tune), **Pillo Vocal** (cadena vocal con 6 deslizadores).
- FX del canal > "Guardar cadena de voz..." guarda los efectos del canal (orden, ajustes y bypass) en un archivo .cadena; "Abrir cadena de voz..." la carga en cualquier canal.

## v28
- Modulo de voces: **Guardar cambios** (guarda transposicion, calidad y tipo de voz en cada voz).
- **Voces mixtas**: hasta 4 voces con porcentaje cada una -> voz nueva.
- **Texto a voz**: voces de Windows (servidor `/tts`), con opcion de pasarlas por una de tus voces.
- **Armonias** configurables: hasta 4, con tono, volumen, pan, retraso y fino; modo rapido o con IA; plantillas y guardado de ajustes.

## v27
- Cambio de voz: calidad por defecto 50 (rango hasta 100) para que suene menos robotico.

## v26
- Jhivi crea armonias de verdad: "haz armonias del canal 4 en +4 y +7" copia la voz a otro tono, cada una en un canal nuevo.

## v25
- Clonar un audio con tu propio instrumento: menu FX del canal > "Clonar con Pillo Bass" o "Clonar con el sonido original (Sampler)".

## v24
- Al importar un audio, Pillo detecta su tempo y propone usarlo en el proyecto (o la mitad/el doble).

## v23
- Piano roll con barra de herramientas: copiar/cortar/pegar, duplicar, cuantizar, transponer, legato, humanizar, invertir, rejilla.
- "Copiar a canal" y "Mover a canal": pasa una melodia a otro canal de instrumento.

## v22
- Pillo Tape con interfaz propia (carretes que giran, VU de aguja, velocidad).
- 6 sonidos nuevos en Pillo Bass (15 en total).
- Sirve para probar la actualizacion automatica desde v21.

## v21
- **Generar cancion**: dos casillas nuevas para encadenarlo todo: separar en voz/bateria/bajo/otros y cambiar la voz con la voz activa del modulo de Voces.
- **Actualizaciones**: boton "Actualizar" arriba. La primera vez pide el repositorio de GitHub (usuario/nombre); despues Pillo avisa al abrir si hay version nueva, la descarga y la instala.
- **Pillo Synth / Shape**: 93 sonidos en 11 categorias.
- **Pillo Bass**: ventana nueva (diapason para probar, Equalizer de 4 bandas, compresor, chorus, delay, reverb, ruido de dedo, modo mono) y 9 sonidos.
- **Pillo Sampler**: ventana nueva con la onda y marcadores de inicio/final que se arrastran, filtro LP/HP/BP, saturacion, LFO, ancho y pan.
