# Contributing

Bug reports and ideas are welcome as [issues](https://github.com/muhammetalisongur/Monilux/issues). For a problem
with a monitor, add its model, how it is connected, and the diagnostic file you can save in Settings → About.

## Changes to the code

- Open an issue first for anything larger than a small fix.
- Build and test as described in the [README](README.md#build). All tests must pass.
- Tests never touch real monitors, the registry, the wallpaper or the network.
- Low memory and processor use comes first: no polling.
- Texts live in `lang/`. A new text is needed in every language there.
- Only send code you wrote yourself.

## Translations

Every language is one file in [`lang/`](lang). To correct one, edit it there. To add one, copy `en.ini`, name it after
the language (`it.ini`, `pt-BR.ini`) and translate what stands after each `=`; the build finds it by itself. Keep texts
short: they have to fit into one line. If you do not use Git, write the correction in an
[issue](https://github.com/muhammetalisongur/Monilux/issues).

## License of contributions

Monilux is under the [GNU General Public License](LICENSE), version 3 or later. By sending a change you agree that

1. it is released under the same license, and
2. Muhammet Ali Songur may also distribute it under other terms, for example through an app store.

You keep the copyright to your work.
