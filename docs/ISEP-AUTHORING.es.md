# Crear un paquete ISEP

[English](ISEP-AUTHORING.md)

Ejecuta `python tools/isep_package.py` sin argumentos para abrir el menú de consola. En Windows también puedes abrirlo con doble clic si `.py` está asociado con una instalación de Python que muestra consola. Escribe `:back` en una pregunta para cancelar.

En un editor compilado con ISEP, abre **Marketplace → Crear extensiones ISEP**. Indica una carpeta, un logo, la licencia y la ruta de una clave privada que esté fuera del proyecto. Obtén el ID público y crea la receta. El editor de archivos admite modificar la receta y el descriptor, incluidos sus requisitos y dependencias. Guarda antes de validar o empaquetar. Para otros tipos de extensión, configura el adaptador y los recursos del consumidor correspondiente. El botón de revisión transfiere el archivo a Marketplace, donde debes revisar y aceptar el plan antes de instalarlo.

Necesitas Python 3.8 o posterior y **Extension Compiler** en `PATH` o disponible mediante `--compiler`. ImGui Studio solo hace falta para probar la integración en el editor. Puedes compilar el ejecutable por separado con `BUILD_STUDIO_GUI=OFF`. [Opciones de compilación](ISEP.es.md)

## Ejemplo rápido para una demostración

En tu carpeta de trabajo, coloca el texto completo de tu licencia en `LICENSE.txt` y un logo propio en `logo.png`. Conserva los avisos y las atribuciones de terceros. Sustituye la identidad, el nombre, la licencia y las rutas del ejemplo por los datos reales de tu proyecto. Usa un archivo privado de firma existente que contenga una semilla Ed25519 de 64 dígitos hexadecimales. Mantenlo fuera del proyecto. Reutiliza la misma identidad de publicador para las actualizaciones y emplea claves de prueba separadas en las demostraciones.

Desde el checkout, ejecuta cada comando en una línea. `demo` es la carpeta del proyecto y debe existir. Las rutas de contenido como `LICENSE.txt` y `logo.png` son relativas a `demo`.

```text
python tools/isep_package.py init demo/recipe.json --starter-slider --id org.example.slider --name "Demo Slider" --description "A starter slider" --version 1.0.0 --author "Demo Author" --publisher "Demo Publisher" --license MIT --license-file LICENSE.txt --logo logo.png --studio 2.0.1 --seed-file RUTA_PRIVADA
python tools/isep_package.py pack demo/recipe.json demo/slider.isep --seed-file RUTA_PRIVADA
```

Entre ambos pasos, revisa la receta. Añade licencias y atribuciones de terceros cuando corresponda y confirma la revisión de redistribución con `"redistributionReviewed": true`. También puedes pasar `--reviewed` a `init` si ya completaste esa revisión. Luego abre **Marketplace → ISEP**, revisa el archivo local, lee la identidad y los avisos, autoriza la huella e instala el widget.

## Adaptar un proyecto existente

Usa `--descriptor archivo.json` en lugar de `--starter-slider` para referenciar un descriptor ya preparado para su consumidor ISEP. Selecciona `--category`, las capacidades con `--capability`, los archivos necesarios explícitamente con `--file ROL RUTA` y las dependencias de paquetes con `--require-package`. Conserva autores y avisos, incluso cuando tú seas el publicador. Para varios componentes, variantes nativas, dependencias externas, permisos y atribución detallada, completa los campos correspondientes en la misma receta JSON de Extension Compiler. El script empaqueta los archivos seleccionados. Adaptar código, binarios o descriptores que aún no siguen un contrato ISEP requiere el SDK y el consumidor correspondiente.

Usa `python tools/isep_package.py --help`, `init --help` o `pack --help`. `validate` comprueba una receta sin entregar un paquete. `pack` valida la receta, ensambla el paquete y verifica todos sus miembros. `--unsigned` es una elección explícita para contenido que el compilador admite sin firma. Marketplace mantiene sus propias comprobaciones de confianza, compatibilidad y soporte de cada categoría.
