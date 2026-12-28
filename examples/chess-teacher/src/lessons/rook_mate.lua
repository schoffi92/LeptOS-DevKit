return function(_)
    return {
        id = "rook_mate", kind = "ending", title = _"Mate with one rook",
        intro = _"The rook shuts the king off, and your king pushes it back. The rook checks only when the kings stand face to face.",
        ideas = { _"The rook shuts a row", _"Kings face to face: check!", _"With a waiting move you make the other king step in front of yours" },
        lines = {
            { id = "finish", name = _"The finish", side = "w", fen = "3k4/7R/8/3K4/8/8/8/8 w - - 0 1", moves = {
                { "Ke6", _"The king is shut in on the last row. Come nearer, but not opposite: it should step in front of you by itself.", arrows = "h7a7" },
                { "Kc8", _"Away from your king." },
                { "Kd6", _"Follow it, always one file behind.", marks = "c6 d6" },
                { "Kb8" },
                { "Kc6" },
                { "Ka8", _"The corner: no way further." },
                { "Kb6", _"Now it has only one move, in front of your king.", marks = "b8" },
                { "Kb8" },
                { "Rh8#", _"Face to face, and the check is mate." },
            } },
            { id = "wait", name = _"The waiting move", side = "w", fen = "4k3/8/3K4/8/8/8/8/7R w - - 0 1", moves = {
                { "Rf1", _"The kings are nearly face to face. The rook waits, and takes f8 and f7 away as well.", arrows = "f1f8",
                    alt = { ["Rh8+"] = _"Too early: the king escapes to f7 and attacks the rook." } },
                { "Kd8", _"The only move: right in front of your king." },
                { "Rf8#", _"Mate." },
            } },
            { id = "play", name = _"Your turn: mate the king", side = "w", fen = "8/8/8/3k4/8/8/8/R3K3 w - - 0 1", goal = "mate" },
        },
    }
end
