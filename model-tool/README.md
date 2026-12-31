# Character Painter

Turns a 3D model (`.glb`, `.obj` or `.dae`) into a character for SM64 Randomizer PC. Paint which triangles are the head, the
arms and so on, put the joints in place, and save the character. No models come with it: use your own, or ones whose
makers allow it.

    cargo build --release
    cargo test

`model-tool --pack <saved paint> <character file>` converts without a window. `python tests/wick.py <folder>` makes
Wick, a made-up figure to try it with. Building with `--features script` lets tests move the mouse (see `mod script`).

A `.dae` model with a skeleton is painted by itself, from the names of its bones, and its joints are used. Pictures can be next to
the model or in a folder there. The paint can still be
changed. **Stretchy joints** lets the skin bend over the joints, following the model's own
skeleton or, without one, the edges between painted parts. **Skirt swings with the legs** is for long skirts and robes: paint
them as hips, and the legs stay hidden under them. Turned off, every part is stiff, and **Fill gaps at the joints**
rounds the ends inside them.

Models often come with extra bits. In **Pieces**, **Spread apart** shows them beside the model, so you can remove them all
or put one back on. Without it, **Pieces** moves or removes a loose piece, and painting with **Remove** takes away exact
triangles. **Paint the rest** finishes places that can't be seen.

Paint is kept next to the model, in `<model>.paint.json`, and comes back when the model is opened again. To start over, move
that file somewhere else.

Limits so far: one face, one hand shape, no special looks for the wing, metal or vanish cap, and triangles can't be cut in two.
