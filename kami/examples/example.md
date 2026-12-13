# Kami Markdown example

Kami edits Markdown as formatted text: **bold**, *italic*, ~~strikethrough~~,
`inline code` and [links](https://commonmark.org). Ctrl+click a link to open it.

Only what Markdown can hold is offered. Underline, colours, fonts and alignment
are greyed out; save as RTF to get them back.

## Lists

- Bullets, with the bullet button or Ctrl+Shift+L
- Tab at the start of an item nests it
    - Like this one
        - And deeper
1. Numbered items count themselves
2. Press Enter on an empty item to end the list
3. Third

## Quotes and code

> A quote, with a bar on its left.

```cpp
int main()
{
    return 0; // code blocks keep every space
}
```

## Kept as written

Kami doesn't draw tables or HTML yet, so it shows them as grey raw text and
saves them back exactly:

| App | What |
|-----|------|
| Soroban | Calculator |
| Fude | Paint |
| Kami | WordPad |

<!-- an HTML comment stays too -->

## A picture

![Kami's demo letter](images/kami.png)

Open this file and save it without changes: it comes back byte for byte.
