# Every row must end with its | in the same column.
clear
row() { printf '%b\033[0m\033[31G|\n' "$1"; }
row 'plain text 0123456789'
row '⎿ ★ ● ✓ ✗ → ⏵ ⏺ ▶ ◆ ☰ ⚡'
row '漢字かな 한글 中文'
row '😀 👩‍👩‍👧 🇫🇷 ❤️ é ñ'
row '┌──┬──┐ ╔══╦══╗ ┏━━┳━━┓ ╭───╮'
row '│  │  │ ║  ║  ║ ┃  ┃  ┃ │   │'
row '├──┼──┤ ╠══╬══╣ ┣━━╋━━┫ │   │'
row '└──┴──┘ ╚══╩══╝ ┗━━┻━━┛ ╰───╯'
row '▁▂▃▄▅▆▇█▉▊▋▌▍▎▏ ░▒▓ ▖▗▘▙▚▛▜▝▞▟'
row '\033[1mbold\033[0m \033[3mitalic\033[0m \033[1;3mboth\033[0m \033[2mfaint\033[0m \033[7minverse\033[0m'
row '\033[4mline\033[0m \033[4:3mcurly\033[0m \033[9mstruck\033[0m \033[44m \ue0b0 \033[0m'
row '\033[31mred \033[32mgreen \033[33myellow \033[34mblue \033[35mmag'
i=0; while [ $i -lt 30 ]; do printf '\033[48;2;%d;%d;160m ' $((i * 8)) $((250 - i * 8)); i=$((i + 1)); done; printf '\033[0m|\n'
