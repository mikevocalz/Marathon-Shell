#!/bin/sh
# Publish a complete posture sample on the shell user's session bus.
set -eu
key=/marathon/display/foldingFeature

usage() {
    echo "Usage: $0 reset | stream | VERTICAL|HORIZONTAL width height start end FLAT|HALF_OPENED" >&2
    exit 2
}

publish() {
    if [ "$#" = 1 ] && [ "$1" = reset ]; then
        dconf reset "$key"
        return
    fi
    [ "$#" = 6 ] || usage
    for n in "$2" "$3" "$4" "$5"; do
        case $n in ''|0*|*[!0-9]*) usage ;; esac
    done
    [ "$4" -le "$5" ] || usage
    case $1 in
        VERTICAL)
            [ "$5" -lt "$2" ] || usage
            left=$4 top=0 right=$5 bottom=$3 ;;
        HORIZONTAL)
            [ "$5" -lt "$3" ] || usage
            left=0 top=$4 right=$2 bottom=$5 ;;
        *) usage ;;
    esac
    case $6 in FLAT|HALF_OPENED) ;; *) usage ;; esac
    occlusion=FULL
    separating=true
    if [ "$4" = "$5" ]; then
        occlusion=NONE
        if [ "$6" = FLAT ]; then separating=false; fi
    fi
    sample=$(printf '{"windowWidth":%s,"windowHeight":%s,"orientation":"%s","state":"%s","isSeparating":%s,"occlusionType":"%s","bounds":{"left":%s,"top":%s,"right":%s,"bottom":%s}}' "$2" "$3" "$1" "$6" "$separating" "$occlusion" "$left" "$top" "$right" "$bottom")
    dconf write "$key" "'$sample'"
}

if [ "$#" = 1 ] && [ "$1" = stream ]; then
    trap 'dconf reset "$key"' EXIT
    trap 'exit 1' HUP INT TERM
    set -f
    while IFS= read -r line; do
        # Each line is the same whitespace-delimited argument list as above.
        # shellcheck disable=SC2086
        publish $line
    done
else
    publish "$@"
fi
