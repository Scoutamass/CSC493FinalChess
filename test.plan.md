### Testing Process
My testing process is very modular, and is concurrent with my coding process. Any time something is implemented, it needs testing, and I don't trust that it works until I've tested it's general use and any edge cases I can think of. This testing can't be fully comprehensive due to the nature of the project simply having too many states, but covering general function and edge cases should be sufficient, especially since more base modules get more testing when I'm testing the modules that use them. Since everything is tested when it is first implemented, the only thing that ever needs testing is the most recently implemented module, and the process for testing that module looks something like this:  
1. Code basic functionality
2. Check general output to make sure it is what expected. If not, repeat step 1
3. Implement complete functionality. This is usually only different by adding edge case detection and more specific things
4. Check general output to make sure it is what expected. If not, repeat step 3
5. Check edge cases to make sure they don't crash or output unexpected values. If they do, repeat step 3
6. Run the project for a while to make sure everything works as intended
