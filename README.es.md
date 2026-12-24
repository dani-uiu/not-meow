# Not Meow

Un gato que se echa sobre las apps que todavía no deberías abrir.

Anotas lo que tienes que hacer hoy (o lo traes de Canvas o de tu calendario), eliges las apps que te distraen, y mientras te quede algo pendiente, el gato se acuesta encima. Cuando terminas, se levanta y se va.

[Read in English](README.md)

El gato tapa lo de adentro de la ventana, pero deja libre la barra de arriba: puedes moverla, cambiarle el tamaño, minimizarla o cerrarla cuando quieras.

## Cómo recuperas tus apps

Cada tarea dice cómo cuenta como hecha:

- **Timer**: le dedicaste los minutos que elegiste.
- **Archivo**: un archivo que elegiste se guardó después de crear la tarea.
- **Canvas**: la tarea aparece como entregada en Canvas.
- **Commit**: aparece un commit nuevo en un repositorio que elegiste.
- **Testigo**: alguien de confianza te da el código de 6 dígitos de su celular. Si no contesta a tiempo, la tarea se libera sola.

También hay una salida de emergencia. Te pide esperar un minuto, luego el gato se toma una hora libre y tu racha vuelve a empezar.

## Cuándo tapa el gato

Tener algo para dentro de dos días no quiere decir que lo vayas a hacer ahora, así que tú eliges desde cuándo cuenta cada tarea:

- **A una hora**: "la hago el martes a las 5". El gato se echa desde esa hora hasta que la acabes.
- **En un bloque de trabajo**: un rato con varias tareas, por ejemplo entre semana de 4 a 7, en turnos de 50 minutos con descansos de 10. El gato tapa en los turnos de trabajo y te deja libre en los descansos. Un bloque cuenta aunque caiga fuera del horario de oficina, porque tú lo elegiste.
- **Sin planear**: una entrega solo cuenta en sus últimas 12 horas (se cambia en Ajustes). Un bloque de enfoque cuenta todo su día.

**Tareas que se repiten.** Al crear una tarea puedes marcar que se repite y elegir los días de la semana. Cada uno de esos días aparece una tarea normal; los días que no abriste la app no dejan nada atrasado. Si cuando la abres la hora de entrega ya pasó, o los minutos ya no caben antes de medianoche, ese día se salta. Una entrega que se quedó sin hacer sigue atrasada hasta que llega la siguiente, y entonces cuenta como no hecha. Para dejar de repetir una, ve a Ajustes: la tarea que ya está en tu lista se queda.

Cuando una tarea ya está contando, no se puede mover para más tarde.

Unos 5 minutos antes de que llegue el gato sale un aviso, para que guardes tu partida o tu mensaje. En Ajustes lo puedes cambiar a 10 minutos o quitarlo. Al final de un descanso avisa 1 minuto antes.

## Resumen semanal

En Inicio, toca **Semana** (o tu racha) para ver tu enfoque de cada día, lo hecho y lo no hecho, las croquetas que ganaste con tareas y turnos, y cómo vas frente a la semana anterior. Puedes ver hasta 8 semanas atrás. Este resumen se queda en tu computadora.

## Gatos

Hay nueve para elegir: Misifus, Tiki, Dami, Higgs, Molly, Felix, Pulga, Pan-Pan y Biscuit. Se cambia en Ajustes cuando quieras.

Hay un personaje secreto, Luna: aparece si escribes el código Konami con la ventana de Not Meow abierta (↑ ↑ ↓ ↓ ← → ← → B A).

## Descarga

Las versiones para Windows y Mac están en Releases. La app es ligera y vive en la bandeja (Windows) o en la barra de menú (Mac).

En Mac la app no está firmada por Apple, así que la primera vez dale clic derecho y elige Abrir.

Las versiones nuevas se instalan solas: una vez al día la app le pregunta a GitHub si hay una más nueva, revisa que lo que baja sea exactamente el archivo publicado ahí, y se cambia por él cuando el gato no está echado y la ventana está cerrada. En Ajustes puedes elegir que solo te avise. En Mac, primero mueve la app a Aplicaciones para que pueda reemplazarse.

## Canvas y calendario

- **Canvas**: en Canvas, entra a Cuenta > Configuración > Nuevo token de acceso, y pega el token y la dirección del Canvas de tu escuela en los ajustes de Not Meow. Not Meow solo lee tus tareas y si las entregaste.
- **Calendario**: pega la dirección privada en formato iCal de tu calendario en ajustes para elegir eventos y convertirlos en tareas.

## Compilarla tú

- Windows: `build.bat` con MinGW-w64 gcc.
- Mac: `./build-mac.sh` con las herramientas de línea de comandos de Xcode.
- Pruebas en Linux: `make test` y `make selftest`.

## Licencia

Código disponible, no código abierto: puedes leerlo, compilarlo y modificarlo para ti, pero no compartir ni vender copias. Los términos completos están en [LICENSE](LICENSE) (en inglés). Las versiones hasta la 0.4.0 se publicaron con licencia MIT y la conservan.

La fuente de pixeles viene de Tomcoonery, y la librería de códigos QR es de Project Nayuki (MIT).
