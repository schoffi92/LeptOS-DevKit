return function(_)
    return {
        id = "queen_mate", kind = "ending", title = _"Mate with the queen",
        intro = _"The queen makes a box around the king and makes it smaller. Then your own king comes to help. Beware of stalemate!",
        ideas = { _"Make the box smaller", _"Bring your king: the queen cannot mate alone", _"Before each move ask: can the other king still move?" },
        lines = {
            { id = "box", name = _"The box", side = "w", fen = "8/8/8/4k3/8/8/8/3QK3 w - - 0 1", moves = {
                { "Qd7", _"No check! The queen takes the d-file and the seventh row: the king is in a box.", arrows = "d7d1 d7h7" },
                { "Ke4" },
                { "Ke2", _"The box is good, so the king comes.", arrows = "e1e2" },
                { "Kf4" },
                { "Qd5", _"The box gets smaller: the fifth row and the d-file.", arrows = "d5h5 d5d1" },
                { "Kg4" },
                { "Ke3", _"The king again. It takes f4 and f3 away.", marks = "f4 f3 f2" },
                { "Kg3" },
                { "Qg5+", _"To the edge.", arrows = "g5g3" },
                { "Kh3" },
                { "Kf3", _"The king is near enough. The queen on the g-file holds the other king on the edge; h2 is still free, so it is no stalemate.", marks = "h2" },
                { "Kh2" },
                { "Qg2#", _"Mate, guarded by the king." },
            } },
            { id = "stalemate", name = _"Mate, not stalemate", side = "w", fen = "7k/8/5K2/8/8/8/6Q1/8 w - - 0 1", moves = {
                { "Qg7#", _"Kf7 or Qg6 would leave the king without a move and without a check: stalemate, a draw. This is mate.", arrows = "f6g7",
                    alt = { Qg6 = _"Stalemate! The king has no move and is not in check: a draw.",
                        Kf7 = _"Not lost, but look for mate in one." } },
            } },
            { id = "play", name = _"Your turn: mate the king", side = "w", fen = "8/8/3k4/8/8/8/8/K6Q w - - 0 1", goal = "mate" },
        },
    }
end
