# Qahwa w Tmar

Scène 3D temps réel en C++ / OpenGL 4.1, réalisée pour le module **Synthèse d'image** (M2 IV, USTHB, 2026/2027).

Au coucher du soleil, dans une maison de la Casbah d'Alger, des invités arrivent pour le café… et il n'y a plus de dattes.
Le joueur traverse un portail vers une oasis près de Biskra, prend un panier de Deglet Nour, le rapporte sur la meida :
c'est le maghrib, les lanternes s'allument et la vapeur monte de la cafetière.

| La cour de la Casbah | Le portail ouvert |
| --- | --- |
| ![Cour](docs/images/cour.jpg) | ![Portail](docs/images/portail.jpg) |
| **L'oasis face au soleil** | **Le maghrib** |
| ![Oasis](docs/images/oasis_soleil.jpg) | ![Maghrib](docs/images/maghrib.jpg) |

## Techniques

- Rendu physique PBR (Cook-Torrance : GGX, Smith, Schlick), normal mapping, HDR, tone mapping ACES, correction gamma
- Éclairage par image (IBL) à partir d'un ciel HDR réel, soleil extrait de la photo, ombres portées avec PCF
- Modélisation dans le code : arcs outrepassés, colonnes torsadées, surfaces de révolution, dunes procédurales, palmiers
- Zellige et kilim procéduraux, perspective aérienne, mirage de chaleur
- Portails : rendu depuis une caméra virtuelle, plan proche oblique (Lengyel), téléportation
- Gameplay : marche avec collisions, panier transporté entre les mondes, événement du maghrib
- Particules instanciées (vapeur, sable), SSAO, bloom, rayons de soleil, FXAA

Le détail de chaque technique est expliqué dans [docs/NOTES.md](docs/NOTES.md) ; le rapport complet est
[docs/Rapport_Qahwa_w_Tmar.docx](docs/Rapport_Qahwa_w_Tmar.docx).

## Compiler et lancer

Les ressources graphiques (modèles, textures, ciel HDR) ne sont pas dans le dépôt : le script
`tools/fetch_assets.py` les télécharge depuis Poly Haven (licence CC0), une seule fois.

### macOS

```
brew install glfw glm assimp cmake
python3 tools/fetch_assets.py
cmake -B build && cmake --build build -j8
./build/projet
```

### Windows

Prérequis : [Visual Studio 2022](https://visualstudio.microsoft.com/) avec « Développement Desktop en C++ »,
[CMake](https://cmake.org/download/), [Git](https://git-scm.com/) et [Python 3](https://www.python.org/).
Les bibliothèques s'installent avec [vcpkg](https://github.com/microsoft/vcpkg). Dans PowerShell :

```
git clone https://github.com/microsoft/vcpkg C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
C:\vcpkg\vcpkg install glfw3 glm assimp --triplet x64-windows

git clone https://github.com/boujoudev/qahwa-w-tmar
cd qahwa-w-tmar
py tools\fetch_assets.py
cmake -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
.\build\Release\projet.exe
```

Avec Visual Studio, l'exécutable est dans `build\Release\`. Le programme lit les shaders et les ressources dans le
dossier du projet, il peut donc être lancé depuis n'importe où. La carte graphique doit supporter OpenGL 4.1.

### Linux (Ubuntu / Debian)

```
sudo apt install build-essential cmake git libglfw3-dev libglm-dev libassimp-dev
python3 tools/fetch_assets.py
cmake -B build && cmake --build build -j8
./build/projet
```

## Commandes

| Touche | Action |
| --- | --- |
| Souris | Regarder |
| W A S D (Z Q S D en AZERTY) | Marcher, Maj pour courir |
| E | Prendre ou poser le panier |
| F | Marche / vol libre |
| T | Aller devant le portail de l'autre monde |
| Tab | Libérer la souris pour le panneau de réglages |
| Échap | Quitter |

Les ressources graphiques viennent de [Poly Haven](https://polyhaven.com) (licence CC0).
