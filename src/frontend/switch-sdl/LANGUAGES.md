# Idiomas

Os textos da interface ficam em `romfs/lang/`, um arquivo JSON por idioma. Eles são embutidos no `.nro` na compilação.

| Arquivo | Idioma |
|---|---|
| `pt-BR.json` | português do Brasil |
| `en.json` | inglês (usado quando falta uma chave) |
| `fr.json` | francês (original do port) |

## Adicionar um idioma

1. Copie `en.json` para um arquivo com o código do idioma, por exemplo `es.json`.
   Os códigos são os do Switch: `es`, `de`, `it`, `ja`, `pt-BR`, `en-GB`...
2. Traduza só os **valores** (o lado direito). Não mude as **chaves** (o lado esquerdo).
3. Ajuste estas entradas especiais:
   - `language.name`: nome do idioma como aparece nas configurações.
   - `rom.bannerLanguage`: idioma dos títulos lidos das ROMs: `0` japonês, `1` inglês, `2` francês, `3` alemão,
     `4` italiano, `5` espanhol.
   - `format.date`: formato da data, por exemplo `%d/%m %H:%M`.
   - `applet.message`: **sem acentos** (essa tela usa uma fonte que só tem caracteres simples).
4. Salve em UTF-8 e compile de novo. O idioma aparece sozinho na lista; não precisa mexer no código.

## Regras dos textos

- `{A}`, `{B}`, `{X}`, `{Y}`, `{L}`, `{R}`, `{ZL}`, `{ZR}`, `{PLUS}`, `{MINUS}`, `{DPAD}`, `{UP}`, `{DPAD_LR}`,
  `{LSTICK}`, `{RSTICK}` viram o desenho do botão.
- `{0}`, `{1}` são trocados pelo programa (um número, um nome). Mantenha-os na frase, na posição que fizer sentido.
- Uma aspa dentro do texto se escreve `\"`, e uma quebra de linha `\n`.
- Um erro de sintaxe no JSON faz o idioma sumir da lista.

## Ordem de busca

Idioma escolhido → inglês → a própria chave (se você vir algo como `menu.resume` na tela, falta essa chave).

## No código

```cpp
I18n::T("menu.resume")                  // o texto da chave
I18n::Tf("state.load", {"2"})           // com {0} trocado por "2"
```

Para criar um texto novo, acrescente a chave nos três arquivos.
