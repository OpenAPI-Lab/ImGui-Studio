# Instalar ImGui Studio

[English](INSTALLATION.md)

## Elegir el archivo

Selecciona el archivo de tu sistema y arquitectura en la sección **Assets** de **ImGui Studio 2.0.0 Alpha**. Verifica la descarga con su archivo `.sha256`. En Linux, elige el DEB de tu distribución si está disponible. [GitHub Releases](https://github.com/OpenAPI-Lab/ImGui-Studio/releases)

| Sistema | Archivo de la versión Alpha |
| --- | --- |
| Windows x64 | `ImGuiStudio-2.0.0-alpha-Windows-AMD64.exe` |
| Linux x64 | DEB de la distribución con la versión `2.0.0~alpha` |

El instalador de Windows está sin firma Authenticode. El DMG del editor para macOS sigue pendiente de compilación y verificación. Para trabajar desde el código fuente, consulta la [guía de compilación](BUILD_AND_TEST.es.md).

## Windows

Abre el EXE y sigue el asistente. Después inicia **ImGui Studio** desde el menú Inicio. Para desinstalar, usa **Aplicaciones instaladas** en la configuración de Windows o el acceso directo de desinstalación del menú Inicio.

En PowerShell, calcula la suma y compárala con el primer valor del archivo `.sha256`:

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\ImGuiStudio-2.0.0-alpha-Windows-AMD64.exe'
```

## Buscar actualizaciones

Si usas 1.0.3, descarga la Alpha desde GitHub Releases y cierra Studio antes de ejecutar el instalador. El actualizador de 1.x solo reconoce etiquetas de versión numéricas.

En las compilaciones con esta función, abre **Actualizaciones** desde la pantalla de inicio o desde **Vista → Actualizaciones**. Pulsa **Buscar actualizaciones** para comparar tu versión con la disponible en GitHub. Puedes activar **Buscar al iniciar** o **Incluir versiones preliminares**.

En Windows, **Descargar instalador** verifica el SHA-256. Después, guarda tu trabajo, cierra Studio y ejecuta el EXE desde la carpeta que abre **Abrir carpeta**. El asistente ofrece actualizar la instalación existente en su carpeta. En Linux y macOS, abre la publicación en GitHub para elegir el paquete.

## Ubuntu y Debian

Abre una terminal en la carpeta de descarga. Asigna a `package` el nombre del DEB que descargaste y verifícalo antes de instalarlo con APT.

```sh
package='imgui-studio_2.0.0~alpha_ubuntu24.04_amd64.deb'
sha256sum -c "$package.sha256" && sudo apt install "./$package"
```

APT resuelve las bibliotecas declaradas en el paquete. Abre **ImGui Studio** desde el menú de aplicaciones o ejecuta `imgui_studio` dentro de una sesión gráfica. El paquete admite Wayland y X11. Bajo WSL usa WSLg. Puedes retirar el programa con `sudo apt remove imgui-studio`.

## Abrir el primer proyecto

En el inicio, elige **Nuevo proyecto**, **Abrir proyecto** o una entrada de **Recientes**. El aviso de recuperación aparece si queda una copia recuperable de una sesión anterior. Usa la [guía de primer proyecto](WORKFLOW.es.md) para editar, previsualizar y exportar un diseño.

Los complementos de exportación C++ para Android, macOS e iOS se descargan aparte. Se usan para generar proyectos para esas plataformas desde el editor de escritorio. [Guía de exportación](EXPORTING.es.md#destinos-opcionales)

## Licencias de terceros

En Windows, el paquete instalado o portátil deja los avisos en `share/doc/ImGuiStudioNative/third-party/INDEX.md`. Ubuntu y Debian los instalan en `/usr/share/doc/imgui-studio/third-party`. El paquete de macOS usa `ImGui Studio.app/Contents/Resources/third-party`. Estos archivos se pueden consultar sin conexión. El aviso MIT del proyecto se guarda por separado en el directorio superior.

Cuando un paquete Windows incluye `Corresponding-Source.txt`, el archivo identifica el ZIP de fuentes que acompaña al binario en GitHub Releases. Los detalles para generar y redistribuir ese archivo están en la [guía de distribución](code/DISTRIBUTION.es.md).
