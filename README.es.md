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

## Gatos

Misifus, Triki y Dami. Hay un cuarto personaje si aguantas una semana.

## Descarga

Las versiones para Windows y Mac están en Releases. La app es ligera y vive en la bandeja (Windows) o en la barra de menú (Mac).

En Mac la app no está firmada por Apple, así que la primera vez dale clic derecho y elige Abrir.

## Canvas y calendario

- **Canvas**: en Canvas, entra a Cuenta > Configuración > Nuevo token de acceso, y pega el token y la dirección del Canvas de tu escuela en los ajustes de Not Meow. Not Meow solo lee tus tareas y si las entregaste.
- **Calendario**: pega la dirección privada en formato iCal de tu calendario en ajustes para elegir eventos y convertirlos en tareas.

## Compilarla tú

- Windows: `build.bat` con MinGW-w64 gcc.
- Mac: `./build-mac.sh` con las herramientas de línea de comandos de Xcode.
- Pruebas en Linux: `make test` y `make selftest`.

## Licencia

MIT. La fuente de pixeles viene de Tomcoonery, y la librería de códigos QR es de Project Nayuki (MIT).
