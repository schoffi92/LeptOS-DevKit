return function(_)
    return {
        id = "rook_endings", kind = "ending", title = _"Rook endings: Lucena and Philidor",
        intro = _"Rook endings are the most common of all, and two positions decide them: with Lucena's you win, with Philidor's you hold the draw.",
        ideas = { _"Lucena: build a bridge on the fourth row", _"Philidor: rook on the sixth row, then behind the king" },
        lines = {
            { id = "lucena", name = _"Lucena: the bridge", side = "w", fen = "6K1/4k1P1/8/8/8/8/7r/5R2 w - - 0 1", moves = {
                { "Re1+", _"The pawn is one step away, but your king stands in its way. The rook on h2 guards the h-file. First drive the black king one file further.", arrows = "e1e7", marks = "h7 h8" },
                { "Kd7" },
                { "Re4", _"Building the bridge! The rook will stop the checks from this row later.", marks = "e4", arrows = "e4g4" },
                { "Rh1", _"Black waits." },
                { "Kf7", _"The king comes out." },
                { "Rf1+" },
                { "Kg6", _"Stay near the pawn." },
                { "Rg1+" },
                { "Kf6" },
                { "Rf1+" },
                { "Kg5", _"Down towards the rook." },
                { "Rg1+" },
                { "Rg4", _"The bridge: no more checks, and the pawn queens.", arrows = "g7g8" },
            } },
            { id = "philidor", name = _"Philidor: the draw", side = "b", fen = "4k3/R7/1r6/3KP3/8/8/8/8 b - - 0 1", moves = {
                { "Rg6", _"You are Black. The rook holds the sixth row, so White's king cannot come forward. Just wait there.", arrows = "g6a6" },
                { "e6", _"White's only try. But now the king has no shelter on the sixth row any more." },
                { "Rg1", _"At once behind the king: checks from far away!", arrows = "g1g8" },
                { "Kd6", _"White threatens mate on a8." },
                { "Rd1+", _"The king cannot hide." },
                { "Ke5" },
                { "Re1+" },
                { "Kf6" },
                { "Rf1+", _"And so on: a draw." },
            } },
            { id = "win", name = _"Your turn: win with Lucena", side = "w", fen = "3K4/3P1k2/8/8/8/8/2r5/6R1 w - - 0 1", goal = "promote" },
            { id = "hold", name = _"Your turn: hold with Philidor", side = "b", fen = "4k3/R7/1r6/3KP3/8/8/8/8 b - - 0 1", goal = "draw" },
        },
    }
end
