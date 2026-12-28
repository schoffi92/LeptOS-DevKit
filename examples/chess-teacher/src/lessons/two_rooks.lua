return function(_)
    return {
        id = "two_rooks", kind = "ending", title = _"Mate with two rooks",
        intro = _"The easiest mate, called the ladder: one rook holds a row, the other takes the next one. The king does not even have to help.",
        ideas = { _"One rook guards, the other checks", _"When the king attacks a rook, move it far away along its row" },
        lines = {
            { id = "ladder", name = _"The ladder", side = "w", fen = "8/8/8/4k3/7R/R7/8/6K1 w - - 0 1", moves = {
                { "Ra5+", _"The rook on h4 holds the fourth row, so the king has to go up.", arrows = "h4a4", marks = "a4 b4 c4 d4 e4 f4 g4" },
                { "Kd6" },
                { "Rh6+", _"Now the rook on a5 holds its row, and the other one gives the check.", arrows = "a5h5" },
                { "Kc7", _"The king comes close to the rooks." },
                { "Ra7+", _"Step by step." },
                { "Kb8", _"The king attacks the rook on a7." },
                { "Rg7", _"Do not lose it: go far away on the same row. The row stays shut.", arrows = "a7g7", marks = "g7" },
                { "Kc8" },
                { "Rh8#", _"The last step of the ladder." },
            } },
            { id = "play", name = _"Your turn: mate the king", side = "w", fen = "8/8/3k4/8/8/8/8/R3K2R w - - 0 1", goal = "mate" },
        },
    }
end
