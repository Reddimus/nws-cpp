Output docs/assets/demo.gif

Set Shell "bash"
Set FontSize 16
Set Width 960
Set Height 520
Set Padding 20
Set Framerate 24
Set TypingSpeed 40ms
Set Theme "Catppuccin Mocha"

Hide
Type "export PS1='$ '"
Enter
Type 'export PATH="$PWD/build-bench/apps:$PATH"'
Enter
Type "clear"
Enter
Sleep 300ms
Show

Sleep 400ms
Type "nws_cli forecast 30.2672 -97.7431 --periods 4"
Enter
Sleep 2500ms

Type "nws_cli current 30.2672 -97.7431"
Enter
Sleep 2000ms

Type "nws_cli alerts TX --limit 2"
Enter
Sleep 3000ms
