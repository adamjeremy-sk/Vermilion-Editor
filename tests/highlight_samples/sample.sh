#!/bin/bash
# A comment
name="world $USER ${HOME:-/root} $(date +%s)"
if [ -f "$1" ] && ! grep -q 'a \ b' "$1"; then
    cat <<EOF >out.txt
Hello $name, it is `hostname`
EOF
fi
cat <<'END'
no $name here
END
for f in *.txt; do echo "$f" | sed -e "s/\$//" 2>&1; done
function stop() { return $((1 + 2)); }
