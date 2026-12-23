#!/bin/sh
# the test tree (same on the Mac and on the lab VM): sh tree.sh ROOT
R="$1"; rm -rf "$R"; mkdir -p "$R/a/docs" "$R/a/pics" "$R/b/other" "$R/a/Tools.app"
echo hi > "$R/a/hello"; echo t > "$R/a/docs/notes.txt"; echo t > "$R/a/docs/Hello.TXT"; echo x > "$R/a/pics/photo.png"; echo y > "$R/b/other/hello.md"
echo '#!/bin/sh' > "$R/a/run.sh"; chmod +x "$R/a/run.sh"; echo '{}' > "$R/b/data.json"; echo "x" > "$R/a/Report Final.pdf"; echo x > "$R/a/résumé.txt"
