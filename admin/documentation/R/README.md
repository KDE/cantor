## R Manuals
Various manuals for R are available on It's also available online on https://cran.r-project.org/doc/manuals/ and are also available locally after the installation in /usr/ after the installations (e.g. in /usr/lib64/R/doc/manual/ on openSUSE Leap)

We provide the documentation for the two most important manuals "An Introduction to R" "The R Language Definition" only.


### Steps to generate QtDoc files for the document "An Introduction to R"
- create a working directory, for example Intro4.6.2
- copy R-intro.html and images/ sub-folder from R's documentation folder into the working directory
- copy help.qhcp and help.qhp from the sub-folder "template - Intro" into the same working directory and adjust the content for the relevant version
- execute qhelpgenerator help.qhcp -o help.qhc to generate the qhc file


### Steps to generate QtDoc files for the document "The R Language Definition"
- create a working directory, for example Lang4.6.2
- copy R-lang.html from R's documentation folder into the working directory
- copy help.qhcp and help.qhp from the sub-folder "template - Lang" into the same working directory and adjust the content for the relevant version
- execute qhelpgenerator help.qhcp -o help.qhc to generate the qhc file
