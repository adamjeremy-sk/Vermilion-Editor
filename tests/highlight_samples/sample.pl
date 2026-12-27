#!/usr/bin/perl
use strict;
my ($name, @list, %map) = ('one', 1 .. 5);
$name =~ s/([a-z]+)\/x/$1 y/gi;
print "Hello $name $map{key} @list\n" if $name eq q(one); # a comment
foreach my $item (@list) { next unless defined $item; push @{$map{all}}, qw(a b); }
print <<"END";
Text $name
END
=pod

Documentation

=cut
sub stop { return 0x1f; }
__END__
the rest
